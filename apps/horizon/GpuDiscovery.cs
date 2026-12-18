using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Management;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Web.Script.Serialization;

namespace Horizon {
 public sealed class GraphicsCard {
  public string Id { get; set; } = "";
  public string Name { get; set; } = "Automatic · prefer dedicated GPU";
  public bool Available { get; set; } = true;
  public override string ToString(){return Name;}
 }

 public static class GpuDiscovery {
  [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
  struct AdapterDescription {
   [MarshalAs(UnmanagedType.ByValTStr,SizeConst=128)] public string Name;
   public uint Vendor,Device,Subsystem,Revision;
   public UIntPtr DedicatedVideoMemory,DedicatedSystemMemory,SharedSystemMemory;
   public uint LuidLow,LuidHigh,Flags;
  }

  [DllImport("dxgi.dll",ExactSpelling=true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
  static extern int CreateDXGIFactory1(ref Guid iid,out IntPtr factory);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate int EnumAdapters1(IntPtr factory,uint index,out IntPtr adapter);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate int GetDesc1(IntPtr adapter,out AdapterDescription description);

  internal class Adapter {
   public string Name { get; set; }
   public uint Vendor { get; set; }
   public uint Device { get; set; }
   public ulong Luid { get; set; }
  }

  internal sealed class VulkanAdapter : Adapter {
   public VulkanAdapter(){}
   public string Id { get; set; }
   public uint Version { get; set; }
   public uint Kind { get; set; }
  }

  public static bool ValidId(string id){
   return id!=null&&(id.Length==0||id.Length==32&&id.Any(c=>c!='0')&&id.All(c=>c>='0'&&c<='9'||c>='a'&&c<='f'));
  }

  public static List<GraphicsCard> Read(){
   return Read(false);
  }

  internal static List<GraphicsCard> Read(bool highPerformance){
   var windows=ReadWindowsAdapters();
   var vulkan=ReadGameVulkan(highPerformance);
   var physicalCounts=windows.GroupBy(a=>ModelId(a.Vendor,a.Device)).Any(g=>g.Count()>1)
    ?ReadPhysicalAdapterCounts():null;
   return Combine(windows,vulkan,physicalCounts);
  }

  internal static ulong ModelId(uint vendor,uint device){return ((ulong)vendor<<32)|device;}

  static Dictionary<ulong,int> ReadPhysicalAdapterCounts(){
   var counts=new Dictionary<ulong,int>();
   var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
   try{
    using(var query=new ManagementObjectSearcher(@"root\cimv2","SELECT PNPDeviceID FROM Win32_VideoController",
     new EnumerationOptions{Timeout=TimeSpan.FromSeconds(2)}))
    using(var results=query.Get()){
     foreach(ManagementObject adapter in results)using(adapter){
      string pnp=adapter["PNPDeviceID"] as string;
      if(string.IsNullOrEmpty(pnp)||!seen.Add(pnp))continue;
      var match=Regex.Match(pnp,@"^PCI\\VEN_([0-9a-f]{4})&DEV_([0-9a-f]{4})",RegexOptions.IgnoreCase);
      if(!match.Success)continue;
      uint vendor=uint.Parse(match.Groups[1].Value,NumberStyles.HexNumber,CultureInfo.InvariantCulture);
      uint device=uint.Parse(match.Groups[2].Value,NumberStyles.HexNumber,CultureInfo.InvariantCulture);
      ulong model=ModelId(vendor,device);
      counts.TryGetValue(model,out int count);
      counts[model]=count+1;
     }
    }
   }catch(Exception ex)when(ex is ManagementException||ex is COMException||ex is UnauthorizedAccessException){
    App.Trace("Could not confirm duplicate Windows GPU records: "+ex.Message);
    counts.Clear();
   }
   return counts;
  }

  static T ComMethod<T>(IntPtr instance,int slot) where T:Delegate {
   IntPtr vtable=Marshal.ReadIntPtr(instance);
   return Marshal.GetDelegateForFunctionPointer<T>(Marshal.ReadIntPtr(vtable,slot*IntPtr.Size));
  }

  static List<Adapter> ReadWindowsAdapters(){
   var result=new List<Adapter>();
   var factoryId=new Guid("770aae78-f26f-4dba-a829-253c83d1b387");
   if(CreateDXGIFactory1(ref factoryId,out IntPtr factory)!=0)return result;
   try{
    // IDXGIFactory1::EnumAdapters1 also returns adapters with no attached display.
    var enumerate=ComMethod<EnumAdapters1>(factory,12);
    for(uint index=0;index<256;index++){
     if(enumerate(factory,index,out IntPtr adapter)!=0)break;
     try{
      // IDXGIAdapter1::GetDesc1 follows the three IDXGIAdapter methods.
      if(ComMethod<GetDesc1>(adapter,10)(adapter,out AdapterDescription desc)!=0||(desc.Flags&2)!=0)continue;
      result.Add(new Adapter{Name=desc.Name,Vendor=desc.Vendor,Device=desc.Device,Luid=((ulong)desc.LuidHigh<<32)|desc.LuidLow});
     }finally{Marshal.Release(adapter);}
    }
   }finally{Marshal.Release(factory);}
   return result;
  }

  static VulkanAdapter[] ReadGameVulkan(bool highPerformance){
   const string resource="Horizon.GpuProbe.exe";
   const int timeoutMs=8000;
   string file=null;
   bool probePreference=false;
   try{
    using(var source=Assembly.GetExecutingAssembly().GetManifestResourceStream(resource)){
     if(source==null)throw new IOException("The 32-bit GPU probe is missing.");
     string folder=SetupService.GuardUnder(App.StateRoot,Path.Combine(App.StateRoot,"gpu-probe"));
     Directory.CreateDirectory(folder);
     file=SetupService.GuardUnder(folder,Path.Combine(folder,Guid.NewGuid().ToString("N")+".exe"));
     using(var target=new FileStream(file,FileMode.CreateNew,FileAccess.Write,FileShare.None))source.CopyTo(target);
    }
    if(highPerformance){
     try{
      WindowsGameGpuPreference.Set(file,WindowsGameGpuPreference.HighPerformance);
      probePreference=true;
     }catch(Exception ex)when(ex is IOException||ex is UnauthorizedAccessException||ex is System.Security.SecurityException){
      App.Trace("Could not set the GPU probe's Windows preference: "+ex.Message);
     }
    }
    using(var process=Process.Start(new ProcessStartInfo(file){
     UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden,RedirectStandardOutput=true
    })){
     Task<string> output=process.StandardOutput.ReadToEndAsync();
     if(!process.WaitForExit(timeoutMs)){
      try{process.Kill();process.WaitForExit(500);}catch(InvalidOperationException){}
      throw new IOException("The 32-bit GPU probe timed out.");
     }
     if(process.ExitCode!=0)throw new IOException("The 32-bit GPU probe exited with code "+process.ExitCode+".");
     if(!output.Wait(500))throw new IOException("The 32-bit GPU probe did not close its output.");
     return new JavaScriptSerializer().Deserialize<VulkanAdapter[]>(output.Result)??Array.Empty<VulkanAdapter>();
    }
   }catch(Exception ex)when(ex is IOException||ex is UnauthorizedAccessException||
                            ex is System.ComponentModel.Win32Exception||ex is ArgumentException||ex is InvalidOperationException||ex is AggregateException){
    App.Trace("GPU discovery: "+ex.Message);
    return Array.Empty<VulkanAdapter>();
   }finally{
    if(probePreference)try{WindowsGameGpuPreference.Set(file,WindowsGameGpuPreference.WindowsDefault);}
     catch(Exception ex)when(ex is IOException||ex is UnauthorizedAccessException||ex is System.Security.SecurityException){
      App.Trace("Could not clear the GPU probe's Windows preference: "+ex.Message);
     }
    if(file!=null)try{File.Delete(file);}catch(IOException){}catch(UnauthorizedAccessException){}
   }
  }

  internal static List<GraphicsCard> Combine(List<Adapter> windows,VulkanAdapter[] vulkan,Dictionary<ulong,int> physicalCounts=null){
   const uint vulkan13=(1u<<22)|(3u<<12);
   var result=new List<GraphicsCard>{new GraphicsCard()};
   var cards=vulkan.Where(v=>v.Kind!=4).OrderByDescending(v=>v.Version).ToList();
   var listed=new HashSet<string>(StringComparer.Ordinal);
   var matchedCounts=cards.Where(v=>v.Luid!=0&&windows.Any(w=>w.Luid==v.Luid))
    .GroupBy(v=>ModelId(v.Vendor,v.Device)).ToDictionary(g=>g.Key,g=>g.Select(v=>v.Luid).Distinct().Count());
   foreach(var adapter in windows){
    var matches=cards.Where(v=>adapter.Luid!=0&&v.Luid==adapter.Luid).ToList();
    if(matches.Count==0){
     // Use a PCI model ID only when a driver omits a LUID and the model is unique.
     var models=cards.Where(v=>adapter.Vendor!=0&&v.Vendor==adapter.Vendor&&v.Device==adapter.Device).ToList();
     if(models.Count==1&&(adapter.Luid==0||models[0].Luid==0)&&
        windows.Count(w=>w.Vendor==adapter.Vendor&&w.Device==adapter.Device)==1)matches=models;
    }
    if(matches.Count==0){
     // A virtual display path can mirror a PCI card under another DXGI LUID.
     // Suppress that entry only if all physical cards of its model are accounted for.
     ulong model=ModelId(adapter.Vendor,adapter.Device);
     if(physicalCounts!=null&&physicalCounts.TryGetValue(model,out int present)&&
        matchedCounts.TryGetValue(model,out int matched)&&matched>=present)continue;
     result.Add(new GraphicsCard{Id=null,Name=adapter.Name+" · 32-bit Vulkan unavailable",Available=false});
     continue;
    }
    foreach(var match in matches){AddVulkan(match,adapter.Name);cards.Remove(match);}
   }
   foreach(var adapter in cards)AddVulkan(adapter,adapter.Name);
   return result;

   void AddVulkan(VulkanAdapter adapter,string name){
    if(!string.IsNullOrEmpty(adapter.Id)&&!listed.Add(adapter.Id))return;
    bool available=adapter.Version>=vulkan13&&!string.IsNullOrEmpty(adapter.Id)&&ValidId(adapter.Id);
    string kind=adapter.Kind==1?" · integrated":adapter.Kind==2?" · dedicated":"";
    string status=available?"":adapter.Version<vulkan13?" · requires Vulkan 1.3":" · device ID unavailable";
    result.Add(new GraphicsCard{Id=available?adapter.Id:null,Name=name+kind+status,Available=available});
   }
  }
 }
}

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Web.Script.Serialization;

namespace Horizon {
 static class GpuProbeProgram {
  const uint Vulkan11=(1u<<22)|(1u<<12),Vulkan13=(1u<<22)|(3u<<12);
  const int Incomplete=5,MaxAdapters=256;
  const int Properties2=1000059001,IdProperties=1000071004;

  [StructLayout(LayoutKind.Sequential)]
  struct ApplicationInfo {
   public int Type;
   public IntPtr Next,Name;
   public uint Version;
   public IntPtr Engine;
   public uint EngineVersion,Api;
  }
  [StructLayout(LayoutKind.Sequential)]
  struct InstanceInfo {
   public int Type;
   public IntPtr Next;
   public uint Flags;
   public IntPtr Application;
   public uint LayerCount;
   public IntPtr Layers;
   public uint ExtensionCount;
   public IntPtr Extensions;
  }

  [DllImport("vulkan-1.dll",ExactSpelling=true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
  static extern int vkCreateInstance(ref InstanceInfo info,IntPtr allocator,out IntPtr instance);
  [DllImport("vulkan-1.dll",ExactSpelling=true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
  static extern void vkDestroyInstance(IntPtr instance,IntPtr allocator);
  [DllImport("vulkan-1.dll",ExactSpelling=true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
  static extern int vkEnumeratePhysicalDevices(IntPtr instance,ref uint count,IntPtr devices);
  [DllImport("vulkan-1.dll",ExactSpelling=true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
  static extern void vkGetPhysicalDeviceProperties2(IntPtr device,IntPtr properties);

  static int Main(){
   if(IntPtr.Size!=4)return 1;
   var cards=new List<object>();
   try{Read(cards);}
   catch(DllNotFoundException){}
   catch(EntryPointNotFoundException){}
   Console.WriteLine(new JavaScriptSerializer().Serialize(cards));
   return 0;
  }

  static IntPtr[] PhysicalDevices(IntPtr instance){
   // A sleeping adapter or an eGPU can change the count between the two calls.
   for(int attempt=0;attempt<3;attempt++){
    uint count=0;
    if(vkEnumeratePhysicalDevices(instance,ref count,IntPtr.Zero)!=0||count==0||count>MaxAdapters)break;
    IntPtr buffer=Marshal.AllocHGlobal((int)count*IntPtr.Size);
    try{
     int status=vkEnumeratePhysicalDevices(instance,ref count,buffer);
     if(status==Incomplete)continue;
     if(status!=0)break;
     var result=new IntPtr[count];
     for(int i=0;i<count;i++)result[i]=Marshal.ReadIntPtr(buffer,i*IntPtr.Size);
     return result;
    }finally{Marshal.FreeHGlobal(buffer);}
   }
   return Array.Empty<IntPtr>();
  }

  static void Read(List<object> cards){
   IntPtr info=IntPtr.Zero,surface=IntPtr.Zero,win32Surface=IntPtr.Zero,extensions=IntPtr.Zero,instance=IntPtr.Zero;
   IntPtr properties=IntPtr.Zero,identity=IntPtr.Zero;
   try{
    info=Marshal.AllocHGlobal(Marshal.SizeOf<ApplicationInfo>());
    surface=Marshal.StringToHGlobalAnsi("VK_KHR_surface");
    win32Surface=Marshal.StringToHGlobalAnsi("VK_KHR_win32_surface");
    extensions=Marshal.AllocHGlobal(2*IntPtr.Size);
    Marshal.WriteIntPtr(extensions,0,surface);
    Marshal.WriteIntPtr(extensions,IntPtr.Size,win32Surface);
    var instanceInfo=new InstanceInfo{Type=1,Application=info,ExtensionCount=2,Extensions=extensions};
    uint requested=Vulkan13;
    Marshal.StructureToPtr(new ApplicationInfo{Api=requested},info,false);
    if(vkCreateInstance(ref instanceInfo,IntPtr.Zero,out IntPtr created)!=0){
     requested=Vulkan11;
     Marshal.StructureToPtr(new ApplicationInfo{Api=requested},info,false);
     if(vkCreateInstance(ref instanceInfo,IntPtr.Zero,out created)!=0)return;
    }
    instance=created;

    // VkPhysicalDeviceProperties2 has an eight-byte header in the 32-bit ABI.
    // Its properties payload contains the API version, PCI IDs, type and name.
    const int header=8;
    var emptyProperties=new byte[2048];
    var emptyIdentity=new byte[64];
    properties=Marshal.AllocHGlobal(emptyProperties.Length);
    identity=Marshal.AllocHGlobal(emptyIdentity.Length);
    foreach(IntPtr device in PhysicalDevices(instance)){
     Marshal.Copy(emptyProperties,0,properties,emptyProperties.Length);
     Marshal.Copy(emptyIdentity,0,identity,emptyIdentity.Length);
     Marshal.WriteInt32(properties,Properties2);
     Marshal.WriteIntPtr(properties,4,identity);
     Marshal.WriteInt32(identity,IdProperties);
     vkGetPhysicalDeviceProperties2(device,properties);
     uint kind=U32(properties,header+16);
     if(kind==4)continue;
     var uuid=new byte[16];
     Marshal.Copy(IntPtr.Add(identity,header),uuid,0,uuid.Length);
     var name=new byte[256];
     Marshal.Copy(IntPtr.Add(properties,header+20),name,0,name.Length);
     int end=Array.IndexOf(name,(byte)0);
     ulong luid=U32(identity,header+44)==0?0:unchecked((ulong)Marshal.ReadInt64(identity,header+32));
     cards.Add(new {
      Name=Encoding.UTF8.GetString(name,0,end<0?name.Length:end),
      Version=Math.Min(requested,U32(properties,header)),
      Vendor=U32(properties,header+8),
      Device=U32(properties,header+12),
      Kind=kind,
      Id=BitConverter.ToString(uuid).Replace("-","").ToLowerInvariant(),
      Luid=luid
     });
    }
   }finally{
    if(instance!=IntPtr.Zero)vkDestroyInstance(instance,IntPtr.Zero);
    foreach(IntPtr pointer in new[]{info,surface,win32Surface,extensions,properties,identity})
     if(pointer!=IntPtr.Zero)Marshal.FreeHGlobal(pointer);
   }
  }

  static uint U32(IntPtr field,int offset){return unchecked((uint)Marshal.ReadInt32(field,offset));}
 }
}

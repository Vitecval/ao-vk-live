using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using Microsoft.Win32;

namespace Horizon {
 public static class SetupService {
  public const string Version="0.8.19";
  public static string PackageRoot=Path.Combine(App.StateRoot,"packages");
  public static bool KeepMaterialDownloads=true;
  static JavaScriptSerializer Json(){return new JavaScriptSerializer{MaxJsonLength=32000000};}
  public static string ExePath{get{return Assembly.GetExecutingAssembly().Location;}}
  public static string Hash(string path){using(var s=File.OpenRead(path))using(var h=SHA256.Create())return BitConverter.ToString(h.ComputeHash(s)).Replace("-","").ToLowerInvariant();}
  static string Hash(Stream s,long length){using(var h=SHA256.Create()){var b=new byte[65536];while(length>0){int n=s.Read(b,0,(int)Math.Min(length,b.Length));if(n==0)throw new EndOfStreamException();h.TransformBlock(b,0,n,b,0);length-=n;}h.TransformFinalBlock(new byte[0],0,0);return BitConverter.ToString(h.Hash).Replace("-","").ToLowerInvariant();}}
  static Dictionary<string,object> ReadObject(string path){return Json().Deserialize<Dictionary<string,object>>(File.ReadAllText(path));}
  static Dictionary<string,object> Map(object o){return (Dictionary<string,object>)o;}
  public static string GuardUnder(string root,string child){
   string parent=Path.GetFullPath(root).TrimEnd('\\')+"\\",full=Path.GetFullPath(child);
   if(!full.StartsWith(parent,StringComparison.OrdinalIgnoreCase))throw new IOException("The operation would leave Horizon's own data folder.");
   CheckDirectorySafety(Path.GetDirectoryName(full));
   if((File.Exists(full)||Directory.Exists(full))&&(File.GetAttributes(full)&FileAttributes.ReparsePoint)!=0)throw new IOException("A linked work file or folder was preserved. Choose the actual folder.");
   return full;
  }
  public static void CheckDirectorySafety(string path){for(var d=new DirectoryInfo(Path.GetFullPath(path));d!=null;d=d.Parent)if(d.Exists&&(d.Attributes&FileAttributes.ReparsePoint)!=0)throw new IOException("The folder passes through a link. Choose its actual location.");}
  internal static void DeleteOwned(string root,string child){
   string full=GuardUnder(root,child);if(!Directory.Exists(full))return;
   if((File.GetAttributes(full)&FileAttributes.ReparsePoint)!=0){Directory.Delete(full);return;}
   foreach(string f in Directory.GetFiles(full))File.Delete(f);
   foreach(string d in Directory.GetDirectories(full))DeleteOwned(root,d);
   Directory.Delete(full);
  }
  static void VerifyCore(string directory,Action<string,int> progress){
   // The index is compiled from the pinned archive. Only bootstrap files
   // belong here; companion-only assets are verified by the existing backend.
   var files=Json().Deserialize<Dictionary<string,string>>(App.ResourceText("core-files.json"));
   int checkedFiles=0;foreach(var p in files){
    if(checkedFiles%16==0)progress("Checking saved setup files: "+checkedFiles+" / "+files.Count,100*checkedFiles/Math.Max(1,files.Count));checkedFiles++;
    string path=GuardUnder(directory,Path.Combine(directory,p.Key.Replace('/',Path.DirectorySeparatorChar)));
    if(!File.Exists(path)||Hash(path)!=p.Value)throw new IOException("A setup file changed or is missing: "+p.Key+". Keep the original Horizon installer and try a fresh copy.");
   }
   foreach(string name in new[]{"ao-vk.dll","ddraw.dll","install-live.ps1","setup-safety.ps1","reset-settings.ps1","material-download.ps1"})if(!File.Exists(Path.Combine(directory,name)))throw new IOException("A required setup file is missing: "+name);
  }
  internal static string CoreIdentity(){return (string)Json().Deserialize<Dictionary<string,object>>(App.ResourceText("engine.json"))["fullSetupSha256"];}
  internal static string EngineFolder(string identity){
   if(identity==null||identity.Length!=64||identity.Any(c=>!(c>='0'&&c<='9')&&!(c>='a'&&c<='f')))throw new IOException("Invalid engine identity.");
   string root=Path.Combine(App.StateRoot,"engine");CheckDirectorySafety(root);return GuardUnder(root,Path.Combine(root,"r59-"+identity.Substring(0,16)));
  }
  // ZIP entry offsets are relative to the bundled payload, not to the EXE.
  sealed class PayloadStream:Stream {
   readonly FileStream source;
   readonly long start,length;
   public PayloadStream(FileStream source,long start,long length){this.source=source;this.start=start;this.length=length;Position=0;}
   public override bool CanRead=>true;
   public override bool CanSeek=>true;
   public override bool CanWrite=>false;
   public override long Length=>length;
   public override long Position{get{return source.Position-start;}set{if(value<0||value>length)throw new IOException("The ZIP moved outside its bundled payload.");source.Position=start+value;}}
   public override long Seek(long offset,SeekOrigin origin){
    Position=checked(offset+(origin==SeekOrigin.Begin?0:origin==SeekOrigin.Current?Position:length));return Position;
   }
   public override int Read(byte[] buffer,int offset,int count){return source.Read(buffer,offset,(int)Math.Min(count,Length-Position));}
   public override void Flush(){}
   public override void SetLength(long value){throw new NotSupportedException();}
   public override void Write(byte[] buffer,int offset,int count){throw new NotSupportedException();}
  }
  internal static void CopyVerified(Stream input,string target,string expected){
   using(var output=new FileStream(target,FileMode.CreateNew,FileAccess.Write,FileShare.None))
   using(var hash=SHA256.Create())
   using(var verifying=new CryptoStream(output,hash,CryptoStreamMode.Write,true)){
    input.CopyTo(verifying,131072);verifying.FlushFinalBlock();
    if(BitConverter.ToString(hash.Hash).Replace("-","").ToLowerInvariant()!=expected)throw new IOException("A setup file failed verification: "+Path.GetFileName(target));
   }
  }
  static void ExtractCore(FileStream source,long offset,long length,string stage,Action<string,int> progress){
   var files=Json().Deserialize<Dictionary<string,string>>(App.ResourceText("core-files.json"));
   using(var payload=new PayloadStream(source,offset,length))using(var zip=new ZipArchive(payload,ZipArchiveMode.Read)){
    var verified=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    foreach(var entry in zip.Entries){
     if(entry.FullName.EndsWith("/",StringComparison.Ordinal))continue;
     var parts=entry.FullName.Split('/');
     if(parts.Length<2||parts.Any(p=>p.Length==0||p=="."||p==".."||p.Contains(":")||p.Contains("\\")))throw new IOException("Unsafe path in setup payload.");
     string relative=string.Join("/",parts.Skip(1)),checksum;
     if(!files.TryGetValue(relative,out checksum)||!verified.Add(relative))throw new IOException("Unexpected setup file: "+relative);
     if(verified.Count%16==1)progress("Extracting verified setup files: "+verified.Count+" / "+files.Count,100*verified.Count/Math.Max(1,files.Count));
     string target=GuardUnder(stage,Path.Combine(stage,relative.Replace('/',Path.DirectorySeparatorChar)));
     Directory.CreateDirectory(Path.GetDirectoryName(target));
     using(var input=entry.Open())CopyVerified(input,target,checksum);
    }
    if(verified.Count!=files.Count)throw new IOException("A required file is missing from the setup payload.");
   }
  }
  internal static string EnsureCore(Action<string,int> progress){
   var pin=Json().Deserialize<Dictionary<string,object>>(App.ResourceText("engine.json"));
   string engine=EngineFolder((string)pin["fullSetupSha256"]),engineRoot=Path.GetDirectoryName(engine);
   if(Directory.Exists(engine)){VerifyCore(engine,progress);return engine;}
   using(var f=File.OpenRead(ExePath)){
    if(f.Length<56)throw new IOException("The setup payload is missing.");
    f.Position=f.Length-56;var reader=new BinaryReader(f,Encoding.UTF8,true);
    if(Encoding.ASCII.GetString(reader.ReadBytes(8))!="RKHCORE1")throw new IOException("Use the bundled Rubi-Ka Horizon Setup.exe to install or repair graphics.");
    long offset=reader.ReadInt64(),length=reader.ReadInt64();string expected=BitConverter.ToString(reader.ReadBytes(32)).Replace("-","").ToLowerInvariant();
    if(expected!=(string)pin["fullSetupSha256"]||length!=Convert.ToInt64(pin["fullSetupBytes"]))throw new IOException("The bundled engine differs from the approved graphics package.");
    if(offset<1024||length<1024||offset>f.Length-56||length!=f.Length-56-offset)throw new IOException("The setup payload is incomplete. Download a fresh installer.");
    progress("Checking the bundled graphics files…",-1);f.Position=offset;if(Hash(f,length)!=expected)throw new IOException("The installer payload failed its integrity check.");
    Directory.CreateDirectory(engineRoot);string stage=GuardUnder(engineRoot,Path.Combine(engineRoot,"staging-"+Guid.NewGuid().ToString("N")));Directory.CreateDirectory(stage);
    try{
     ExtractCore(f,offset,length,stage,progress);
     try{Directory.Move(stage,engine);}catch(IOException){if(!Directory.Exists(engine))throw;VerifyCore(engine,progress);DeleteOwned(engineRoot,stage);}
     return engine;
    }catch{if(Directory.Exists(stage))DeleteOwned(engineRoot,stage);throw;}
   }
  }
  static string PS(string text){return "'"+text.Replace("'","''")+"'";}
  static void RefreshCachedFileCore(string root,string target,string expected,Action<string> writeVerified){
   target=GuardUnder(root,target);Directory.CreateDirectory(Path.GetDirectoryName(target));if(File.Exists(target)&&Hash(target)==expected)return;
   string stage=GuardUnder(root,Path.Combine(Path.GetDirectoryName(target),".horizon-"+Guid.NewGuid().ToString("N")+".staging"));
   try{writeVerified(stage);
    if(File.Exists(target)){string backup=GuardUnder(root,target+".previous-"+Guid.NewGuid().ToString("N"));File.Replace(stage,target,backup);}else File.Move(stage,target);
   }finally{if(File.Exists(stage))File.Delete(GuardUnder(root,stage));}
  }
  internal static void RefreshCachedFile(string root,string target,string expected,Action<string> write){
   RefreshCachedFileCore(root,target,expected,stage=>{
    write(stage);
    if(Hash(stage)!=expected)throw new IOException("The refreshed setup file failed verification: "+Path.GetFileName(target));
   });
  }
  static void RefreshCachedCopy(string root,string target,string source,string expected){
   RefreshCachedFileCore(root,target,expected,stage=>{using(var input=File.OpenRead(source))CopyVerified(input,stage,expected);});
  }
  static void PrepareMaintenance(string task,string action,string edition){
   var scripts=action=="Reset settings"
    ?new[]{"reset-settings.ps1","ResetSettings","setup-safety.ps1","SetupSafety"}
    :new[]{"install-live.ps1","InstallLive","setup-safety.ps1","SetupSafety","asset-index.ps1","AssetIndex",
           "mesh-index.ps1","MeshIndex","large-address-aware.ps1","LargeAddressAware","native-audio.ps1","NativeAudio"};
   var assembly=Assembly.GetExecutingAssembly();
   for(int i=0;i<scripts.Length;i+=2){
    using(var source=assembly.GetManifestResourceStream("Horizon."+scripts[i+1]+".ps1"))
    using(var target=new FileStream(GuardUnder(task,Path.Combine(task,scripts[i])),FileMode.CreateNew,FileAccess.Write,FileShare.None)){
     if(source==null)throw new IOException("A maintenance tool is missing: "+scripts[i]+". Use a fresh Horizon copy.");
     source.CopyTo(target);
    }
   }
   if(action=="Uninstall")
    File.WriteAllText(GuardUnder(task,Path.Combine(task,"manifest.json")),App.ResourceText(edition+"-manifest.json"),new UTF8Encoding(false));
  }
  [DllImport("kernel32.dll",SetLastError=true)]static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool QueryFullProcessImageName(IntPtr process,int flags,StringBuilder name,ref int size);
  [DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr handle);
  internal static bool UsesSelectedFolder(string folder,string image){return !string.IsNullOrEmpty(image)&&Path.GetFullPath(image).StartsWith(Path.GetFullPath(folder).TrimEnd('\\')+"\\",StringComparison.OrdinalIgnoreCase);}
  public static void AssertSelectedClientClosed(string client){
   // A quick executable-path check avoids starting a lengthy Full repair while
   // this client is open. The 32-bit backend still checks shared loader modules
   // immediately before any transaction. No other client is controlled.
   foreach(string name in new[]{"AnarchyOnline","Anarchy","AnarchyPatcher","randy_harness"})foreach(var process in Process.GetProcessesByName(name))using(process){
    IntPtr handle=OpenProcess(0x1000,false,process.Id);if(handle==IntPtr.Zero)continue;
    try{var path=new StringBuilder(32768);int size=path.Capacity;if(QueryFullProcessImageName(handle,0,path,ref size)&&UsesSelectedFolder(client,path.ToString()))throw new IOException("Close the game and launcher for "+client+", then try again. Other AO installations can stay open.");}finally{CloseHandle(handle);}
   }
  }
  static void CheckFirstInstallWrapper(string client,string edition){
   // The installer owns journal recovery and verifies managed installs itself.
   if(File.Exists(Path.Combine(client,".ao-vk-setup-transaction.json"))||File.Exists(Path.Combine(client,"ao-vk-live.install.json")))return;
   string wrapper=GuardUnder(client,Path.Combine(client,"ddraw.dll"));
   if(!File.Exists(wrapper))return;
   string actual=Hash(wrapper);
   var manifest=Json().Deserialize<Dictionary<string,object>>(App.ResourceText(edition+"-manifest.json"));
   if(Map(manifest["addon"]).TryGetValue("ddraw.dll",out object current)&&StringComparer.OrdinalIgnoreCase.Equals((string)current,actual))return;
   if(manifest.TryGetValue("previousAddons",out object earlier))
    foreach(var entry in (System.Collections.IEnumerable)earlier)
     if(Map(entry).TryGetValue("ddraw.dll",out object hash)&&StringComparer.OrdinalIgnoreCase.Equals((string)hash,actual))return;
   throw new IOException("Another graphics mod uses "+wrapper+". dgVoodoo2 and other third-party DirectDraw wrappers are not supported with Horizon. Please uninstall the existing wrapper from this Anarchy Online folder and try again, or choose a separate game folder to keep using both mods.");
  }
  static void CheckClassicRenderer(string client){
   string path=GuardUnder(client,Path.Combine(client,"randy31.dll"));
   var manifest=Json().Deserialize<Dictionary<string,object>>(App.ResourceText("lite-manifest.json"));
   string expected=(string)Map(manifest["client"])["randy31.dll"];
   if(!File.Exists(path)||!string.Equals(Hash(path),expected,StringComparison.OrdinalIgnoreCase))
    throw new IOException("Unsupported or modified randy31.dll. Select the original classic live Anarchy Online folder. If this is the correct folder, restore the original game files with the official AO launcher, then retry.");
  }
  public sealed class MaterialArchivePin {public string name{get;set;}public long bytes{get;set;}public string sha256{get;set;}}
  internal static List<MaterialArchivePin> MaterialArchives(){
   var manifest=Json().Deserialize<Dictionary<string,object>>(App.ResourceText("full-manifest.json"));object parts;
   return manifest.TryGetValue("materialParts",out parts)?Json().ConvertToType<List<MaterialArchivePin>>(parts):new List<MaterialArchivePin>();
  }
  internal static long ClearMaterialDownloads(string root,Action<string,int> progress,IEnumerable<MaterialArchivePin> known=null){
   string package=GuardUnder(root,Path.Combine(root,"Rubi-Ka Horizon r59 full"));
   string cache=GuardUnder(package,Path.Combine(package,".ao-vk-downloads"));
   if(!Directory.Exists(cache))return 0;
   string marker=GuardUnder(package,Path.Combine(package,".horizon-owned"));
   if(!File.Exists(marker)||new FileInfo(marker).Length>256||File.ReadAllText(marker)!="Rubi-Ka Horizon r59 full")throw new IOException("Horizon cannot verify ownership of this download folder.");
   var pins=known??Json().Deserialize<List<MaterialArchivePin>>(App.ResourceText("legacy-material-downloads.json")).Concat(MaterialArchives());
   long removed=0;
   using(var setupLock=new FileStream(GuardUnder(root,Path.Combine(root,"horizon-setup.lock")),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None))
   using(var downloadLock=new FileStream(GuardUnder(cache,Path.Combine(cache,"setup.lock")),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)){
    foreach(var group in pins.GroupBy(p=>p.name,StringComparer.OrdinalIgnoreCase)){
     string name=group.Key;
      if(string.IsNullOrEmpty(name)||!System.Text.RegularExpressions.Regex.IsMatch(name,@"\A(?:ao-vk-live-[A-Za-z0-9.-]+|horizon-source-textures-[0-9]{3})\.zip\z"))continue;
     string file=GuardUnder(cache,Path.Combine(cache,name));if(!File.Exists(file))continue;
     long bytes=new FileInfo(file).Length;var matches=group.Where(p=>p.bytes==bytes).ToList();if(matches.Count==0)continue;
     progress("Checking saved archive "+name+"…",-1);
     string sha=Hash(file);if(!matches.Any(p=>p.sha256==sha))continue;
     File.Delete(file);removed+=bytes;
    }
   }
   return removed;
  }
  public static async Task Run(string action,string client,string edition,Action<string,int> progress,bool skipMemoryChange=false){
   if(!new[]{"Install","Update","Update existing","Repair","Uninstall","Reset settings"}.Contains(action))throw new ArgumentException("Unknown setup action.");
   if(edition!="lite"&&edition!="full")throw new ArgumentException("Choose Lite or Full HD.");
   await Task.Run(()=>{
    string report=GuardUnder(App.StateRoot,Path.Combine(App.StateRoot,"last-setup.log"));
    CheckDirectorySafety(App.StateRoot);
    if(File.Exists(report))File.Copy(report,GuardUnder(App.StateRoot,Path.Combine(App.StateRoot,"previous-setup.log")),true);
    File.WriteAllText(report,DateTime.UtcNow.ToString("o")+" Starting "+action+" "+edition+" "+client+Environment.NewLine,Encoding.UTF8);
    Action<string,int> preparation=(message,percent)=>{File.AppendAllText(report,DateTime.UtcNow.ToString("o")+" "+message+Environment.NewLine);progress(message,percent);};
    try{
    preparation("Checking saved setup files…",-1);
    AssertSelectedClientClosed(client);
    if(action=="Update existing"&&UpdateService.InstalledGraphicsEdition(client)!=edition)throw new IOException("The existing graphics installation changed or was removed. Nothing was installed.");
    if(action=="Install"||action=="Update"||action=="Repair")CheckFirstInstallWrapper(client,edition);
    bool maintenance=action=="Uninstall"||action=="Reset settings";
    if(!maintenance)CheckClassicRenderer(client);
    string core=maintenance?null:EnsureCore(preparation),taskRoot=Path.Combine(App.StateRoot,"tasks");Directory.CreateDirectory(taskRoot);
    string task=GuardUnder(taskRoot,Path.Combine(taskRoot,Guid.NewGuid().ToString("N")));Directory.CreateDirectory(task);
    string package=task;
    FileStream setupLock=null;
    try{
     if(maintenance){
      preparation("Preparing the graphics maintenance tools…",-1);
      PrepareMaintenance(task,action,edition);
     }else{
     CheckDirectorySafety(PackageRoot);Directory.CreateDirectory(PackageRoot);
     package=GuardUnder(PackageRoot,Path.Combine(PackageRoot,"Rubi-Ka Horizon r59 "+edition));
     setupLock=new FileStream(Path.Combine(PackageRoot,"horizon-setup.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
     string marker=GuardUnder(package,Path.Combine(package,".horizon-owned"));
     if(Directory.Exists(package)&&(!File.Exists(marker)||File.ReadAllText(marker)!="Rubi-Ka Horizon r59 "+edition))throw new IOException("The work folder already contains unrecognized files. Choose another download/work folder.");
     Directory.CreateDirectory(package);File.WriteAllText(marker,"Rubi-Ka Horizon r59 "+edition);
     preparation("Preparing "+(edition=="lite"?"Lite — no texture downloads":"Full HD — existing downloads will be reused"),-1);
     var coreHashes=Json().Deserialize<Dictionary<string,string>>(App.ResourceText("core-files.json"));
     int preparedFiles=0;
     foreach(var item in coreHashes){
      if(preparedFiles%16==0)preparation("Preparing saved setup files: "+preparedFiles+" / "+coreHashes.Count,100*preparedFiles/Math.Max(1,coreHashes.Count));preparedFiles++;
      string rel=item.Key.Replace('/',Path.DirectorySeparatorChar);
      string file=GuardUnder(core,Path.Combine(core,rel)),target=GuardUnder(package,Path.Combine(package,rel));
      if(rel.Equals("manifest.json",StringComparison.OrdinalIgnoreCase)){
       byte[] manifestBytes=new UTF8Encoding(false).GetBytes(App.ResourceText(edition+"-manifest.json"));using(var manifestStream=new MemoryStream(manifestBytes)){string pin=Hash(manifestStream,manifestStream.Length);RefreshCachedFile(package,target,pin,p=>File.WriteAllBytes(p,manifestBytes));}continue;
      }
      if(edition=="lite"&&rel.Replace('\\','/').Equals("randy-vk/cache/materials/tree-recipes.tsv",StringComparison.Ordinal)){
       // The bootstrap carries Full recipes too. Lite uses only recipes whose
       // source maps it installs; the result must match the bundled Lite pin.
       string portable=rel.Replace('\\','/');
       if(Hash(file)!=coreHashes[portable])throw new IOException("The bundled tree catalogue could not be verified.");
       var liteManifest=Json().Deserialize<Dictionary<string,object>>(App.ResourceText("lite-manifest.json"));
       var assets=(Dictionary<string,object>)liteManifest["assets"];
       var lines=File.ReadAllLines(file);
       if(lines.Length<2||lines[0]!="RVK-RECIPES-1")throw new IOException("The bundled tree catalogue is invalid.");
       var rows=lines.Skip(1).Where(line=>{var fields=line.Split('\t');return fields.Length==11&&fields.Skip(1).All(p=>p.Length==0||assets.ContainsKey(p));}).ToArray();
       byte[] bytes=new UTF8Encoding(false).GetBytes("RVK-RECIPES-1\n"+string.Join("\n",rows)+"\n");
       string expected=(string)assets[portable];
       using(var data=new MemoryStream(bytes)){if(Hash(data,data.Length)!=expected)throw new IOException("The Lite tree catalogue does not match its integrity pin.");}
       RefreshCachedFile(package,target,expected,p=>File.WriteAllBytes(p,bytes));continue;
      }
       string resource;
       switch(rel.ToLowerInvariant()){
        case "install-live.ps1":resource="Horizon.InstallLive.ps1";break;
        case "material-cache.ps1":resource="Horizon.MaterialCache.ps1";break;
        case "material-parts.ps1":resource="Horizon.MaterialParts.ps1";break;
        case "material-download.ps1":resource="Horizon.MaterialDownload.ps1";break;
        case "setup-safety.ps1":resource="Horizon.SetupSafety.ps1";break;
        default:resource=null;break;
       }
      if(resource!=null){
       // Installer resources are independently verified against the bundled
       // bootstrap. The legacy work bucket keeps existing ZIPs reusable.
       using(var source=Assembly.GetExecutingAssembly().GetManifestResourceStream(resource)){
        using(var data=new MemoryStream()){source.CopyTo(data);byte[] bytes=data.ToArray();data.Position=0;string expected=Hash(data,data.Length);
         RefreshCachedFile(package,target,expected,p=>File.WriteAllBytes(p,bytes));
        }
       }continue;
      }
      RefreshCachedCopy(package,target,file,item.Value);
     }
     }
     if(action=="Update existing"&&UpdateService.InstalledGraphicsEdition(client)!=edition)throw new IOException("The existing graphics installation changed or was removed. Nothing was installed.");
     string script=Path.Combine(task,"operation.ps1"),installer=Path.Combine(package,action=="Reset settings"?"reset-settings.ps1":"install-live.ps1");
     string args=" -ClientDir "+PS(Path.GetFullPath(client));
     if(action!="Reset settings")args+=" -PackageDir "+PS(package)+(action=="Uninstall"?" -Uninstall":action=="Update"||action=="Update existing"||action=="Repair"?" -Upgrade":"")+(action=="Update existing"?" -RequireExisting":"")+(action=="Repair"?" -VerifyAllAssets":"")+(edition=="full"&&action!="Uninstall"?" -AllowPartialArtwork":"")+(skipMemoryChange?" -DisableLargeAddressAware":"");
     string body="$ErrorActionPreference='Stop'\r\n$ProgressPreference='SilentlyContinue'\r\ntry {\r\n$cb={param($message,$percent=-1,$detail=$null) [Console]::WriteLine('HORIZON|'+(@{message=[string]$message;percent=[int]$percent}|ConvertTo-Json -Compress))}\r\n& "+PS(installer)+args+" -ProgressCallback $cb | Out-Null\r\n[Console]::WriteLine('HORIZON_DONE')\r\nexit 0\r\n} catch {[Console]::Error.WriteLine($_.Exception.Message);exit 1}\r\n";
     File.WriteAllText(script,body,new UTF8Encoding(true));
     string host=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"SysWOW64","WindowsPowerShell","v1.0","powershell.exe");
     if(!File.Exists(host))throw new IOException("Horizon setup requires 64-bit Windows with Windows PowerShell.");
     var info=new ProcessStartInfo(host,"-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+script+"\""){CreateNoWindow=true,UseShellExecute=false,WindowStyle=ProcessWindowStyle.Hidden,RedirectStandardOutput=true,RedirectStandardError=true,WorkingDirectory=package};
     bool complete=false;var errors=new StringBuilder();var logLock=new object();string lastMessage="Starting setup…";int lastPercent=-1;DateTime lastUpdate=DateTime.UtcNow;
     preparation("Starting the installation worker…",-1);
     using(var log=new StreamWriter(report,true,Encoding.UTF8){AutoFlush=true}){
     log.WriteLine(DateTime.UtcNow.ToString("o")+" "+action+" "+edition+" "+client);
     using(var process=new Process{StartInfo=info}){
      process.OutputDataReceived+=(s,e)=>{if(e.Data==null)return;lock(logLock){log.WriteLine(DateTime.UtcNow.ToString("o")+" "+e.Data);if(e.Data=="HORIZON_DONE")complete=true;else if(e.Data.StartsWith("HORIZON|")){try{var v=Json().Deserialize<Dictionary<string,object>>(e.Data.Substring(8));lastMessage=(string)v["message"];lastPercent=Convert.ToInt32(v["percent"]);lastUpdate=DateTime.UtcNow;progress(lastMessage,lastPercent);}catch{}}}};
      process.ErrorDataReceived+=(s,e)=>{if(e.Data!=null)lock(logLock){if(errors.Length<65536)errors.AppendLine(e.Data);log.WriteLine(DateTime.UtcNow.ToString("o")+" ERROR "+e.Data);}};
      process.Start();process.BeginOutputReadLine();process.BeginErrorReadLine();
      while(!process.WaitForExit(10000))lock(logLock){int seconds=(int)(DateTime.UtcNow-lastUpdate).TotalSeconds;if(seconds>=10)log.WriteLine(DateTime.UtcNow.ToString("o")+" Waiting for worker output: "+seconds+" seconds. Last step: "+lastMessage);}
      process.WaitForExit(); // Drain redirected output before checking completion.
      log.WriteLine(DateTime.UtcNow.ToString("o")+" Worker exit: "+process.ExitCode);
      if(process.ExitCode!=0||!complete)throw new IOException(errors.Length>0?errors.ToString().Trim():"Setup did not complete. See last-setup.log in Horizon's data folder.");
     }
     }
    }finally{
     if(setupLock!=null){
      // Keep archives and partial downloads so interruptions can resume. Only
      // expanded assets absent from the bundled core are temporary duplicates.
      if(edition=="full"&&Directory.Exists(package)){
       try{
        CleanExpandedArtwork(package,App.ResourceText("temporary-assets.txt"),preparation);
       }catch(Exception ex){File.AppendAllText(Path.Combine(App.StateRoot,"cleanup.log"),ex.Message+Environment.NewLine);}
      }setupLock.Dispose();
     }DeleteOwned(taskRoot,task);
    }
    if(!KeepMaterialDownloads&&edition=="full"&&new[]{"Install","Update","Update existing","Repair"}.Contains(action)&&UpdateService.MissingOptionalArtwork(client)==0){
     try{ClearMaterialDownloads(PackageRoot,preparation);}
     catch(Exception ex){File.AppendAllText(Path.Combine(App.StateRoot,"cleanup.log"),ex.Message+Environment.NewLine);}
    }
    }catch(Exception ex){File.AppendAllText(report,DateTime.UtcNow.ToString("o")+" ERROR "+ex.Message+Environment.NewLine);throw;}
   });
  }
  internal static void CleanExpandedArtwork(string package,string paths,Action<string,int> progress){
   var files=paths.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries)
    .Select(p=>p.Replace('/',Path.DirectorySeparatorChar)).GroupBy(Path.GetDirectoryName,StringComparer.OrdinalIgnoreCase);
   var cleanup=new List<string>();
   foreach(var group in files){
    string directory=GuardUnder(package,Path.Combine(package,group.Key));
    if(!Directory.Exists(directory))continue;
    var names=new HashSet<string>(group.Select(Path.GetFileName),StringComparer.OrdinalIgnoreCase);
    foreach(string file in Directory.EnumerateFiles(directory))
     if(names.Contains(Path.GetFileName(file)))cleanup.Add(file);
   }
   for(int i=0;i<cleanup.Count;i++){
    if(i%128==0)progress("Cleaning temporary setup files: "+i+" / "+cleanup.Count+" (downloads kept)",100*i/cleanup.Count);
    File.Delete(GuardUnder(package,cleanup[i]));
   }
   if(cleanup.Count>0)progress("Temporary setup files cleaned (downloads kept).",100);
  }
  public static string InstallApp(){
   string directory=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Programs","Rubi-Ka Horizon");
   string target=InstallAppAt(directory,Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs),"Rubi-Ka Horizon.lnk"),true);installedCurrent=true;return target;
  }
  internal static string InstallAppAt(string directory,string shortcut,bool register){
   CheckDirectorySafety(directory);Directory.CreateDirectory(directory);
   string target=Path.Combine(directory,"Rubi-Ka Horizon.exe");
   string record=Path.Combine(directory,"horizon-install.json"),sourceHash=Hash(ExePath),previous="",previousHash="";
   Dictionary<string,object> old=null;
   if(File.Exists(record)){old=ReadObject(record);if(!old.ContainsKey("product")||(string)old["product"]!="Rubi-Ka Horizon")throw new IOException("An unrecognized installation record was preserved.");if(old.ContainsKey("previousFile")){previous=(string)old["previousFile"];previousHash=(string)old["previousSha256"];}}
   if(File.Exists(target)&&Hash(target)!=sourceHash&&(old==null||!old.ContainsKey("sha256")||Hash(target)!=(string)old["sha256"]))throw new IOException("A different or modified application already uses this file name. It was preserved.");
   System.Version currentFile,newFile;if(File.Exists(target)&&System.Version.TryParse(FileVersionInfo.GetVersionInfo(target).FileVersion,out currentFile)&&System.Version.TryParse(FileVersionInfo.GetVersionInfo(ExePath).FileVersion,out newFile)&&currentFile>newFile)throw new IOException("A newer Horizon application is already installed. It was preserved.");
   if(!string.Equals(Path.GetFullPath(ExePath),Path.GetFullPath(target),StringComparison.OrdinalIgnoreCase)&&(!File.Exists(target)||Hash(target)!=sourceHash)){
    string stage=Path.Combine(directory,"Horizon-"+Guid.NewGuid().ToString("N")+".installing");File.Copy(ExePath,stage);
    try{if(Hash(stage)!=sourceHash)throw new IOException("The application copy could not be verified.");if(File.Exists(target)){previous="Horizon-previous-"+Guid.NewGuid().ToString("N")+".exe";previousHash=Hash(target);File.Replace(stage,target,Path.Combine(directory,previous));}else File.Move(stage,target);}finally{if(File.Exists(stage))File.Delete(stage);}
   }
   Type shell=Type.GetTypeFromProgID("WScript.Shell");dynamic instance=Activator.CreateInstance(shell);dynamic link=instance.CreateShortcut(shortcut);
   if(File.Exists(shortcut)&&!string.Equals((string)link.TargetPath,target,StringComparison.OrdinalIgnoreCase))throw new IOException("A different Start-menu shortcut uses this name. It was preserved; the app files are in "+directory+".");
   link.TargetPath=target;link.WorkingDirectory=directory;link.Description="Graphics and live settings for Anarchy Online";link.Save();
   var receipt=new Dictionary<string,object>{{"product","Rubi-Ka Horizon"},{"version",Version},{"sha256",sourceHash},{"previousFile",previous},{"previousSha256",previousHash},{"shortcut",shortcut},{"shortcutSha256",Hash(shortcut)}};
   string stagedRecord=record+"."+Guid.NewGuid().ToString("N")+".installing";File.WriteAllText(stagedRecord,Json().Serialize(receipt));if(File.Exists(record))File.Replace(stagedRecord,record,null);else File.Move(stagedRecord,record);
   if(old!=null&&old.ContainsKey("previousFile")){string oldName=(string)old["previousFile"];if(oldName.Length>0&&oldName!=previous&&oldName==Path.GetFileName(oldName)&&oldName.StartsWith("Horizon-previous-",StringComparison.Ordinal)){string oldPath=GuardUnder(directory,Path.Combine(directory,oldName));if(File.Exists(oldPath)&&Hash(oldPath)==(string)old["previousSha256"])File.Delete(oldPath);}}
   if(register)
   using(var key=Registry.CurrentUser.CreateSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\RubiKaHorizon")){
    key.SetValue("DisplayName","Rubi-Ka Horizon");key.SetValue("DisplayVersion",Version);key.SetValue("Publisher","AsyncStuff");key.SetValue("InstallLocation",directory);key.SetValue("DisplayIcon",target);key.SetValue("UninstallString","\""+target+"\" --uninstall-app");key.SetValue("NoModify",1);key.SetValue("NoRepair",1);
   }return target;
  }
  static bool? installedCurrent;
  static string InstalledExe{get{return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Programs","Rubi-Ka Horizon","Rubi-Ka Horizon.exe");}}
  public static bool AppInstalled{get{if(string.Equals(Path.GetFullPath(ExePath),InstalledExe,StringComparison.OrdinalIgnoreCase))return true;if(!installedCurrent.HasValue){try{installedCurrent=File.Exists(InstalledExe)&&Hash(InstalledExe)==Hash(ExePath);}catch{installedCurrent=false;}}return installedCurrent.Value;}}
  public static void RemoveApp(){
   if(!string.Equals(Path.GetFullPath(ExePath),InstalledExe,StringComparison.OrdinalIgnoreCase))throw new InvalidOperationException("This is a portable copy. Remove its EXE when finished; no application uninstall is needed.");
   string exe=ExePath,dir=Path.GetDirectoryName(exe),shortcut=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs),"Rubi-Ka Horizon.lnk");
   string record=Path.Combine(dir,"horizon-install.json");if(!File.Exists(record))throw new IOException("The application ownership record is missing. Files were preserved.");
   var receipt=ReadObject(record);if((string)receipt["product"]!="Rubi-Ka Horizon"||Hash(exe)!=(string)receipt["sha256"])throw new IOException("The application differs from its ownership record. Files were preserved.");
   using(var key=Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\RubiKaHorizon")){
    if(key!=null&&!string.Equals(key.GetValue("InstallLocation") as string,dir,StringComparison.OrdinalIgnoreCase))throw new IOException("The registered installation differs. No files were removed.");
   }
   Registry.CurrentUser.DeleteSubKeyTree(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\RubiKaHorizon",false);
   // The running executable is removed after this process exits. No recursive
   // deletion: unknown/personal files and all game/data folders stay intact.
   var files=new Dictionary<string,string>{{exe,(string)receipt["sha256"]},{record,Hash(record)}};
   if((string)receipt["shortcut"]==shortcut)files[shortcut]=(string)receipt["shortcutSha256"];
   string previous=(string)receipt["previousFile"];if(previous.Length>0&&previous==Path.GetFileName(previous)&&previous.StartsWith("Horizon-previous-",StringComparison.Ordinal))files[GuardUnder(dir,Path.Combine(dir,previous))]=(string)receipt["previousSha256"];
   string command="$ErrorActionPreference='SilentlyContinue';Wait-Process -Id "+Process.GetCurrentProcess().Id+";";
   foreach(var p in files)command+="if((Test-Path -LiteralPath "+PS(p.Key)+") -and ((Get-FileHash -LiteralPath "+PS(p.Key)+" -Algorithm SHA256).Hash -ieq "+PS(p.Value)+")){Remove-Item -LiteralPath "+PS(p.Key)+" -Force};";
   command+="[IO.Directory]::Delete("+PS(dir)+",$false);";
   string encoded=Convert.ToBase64String(Encoding.Unicode.GetBytes(command));
   Process.Start(new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"System32","WindowsPowerShell","v1.0","powershell.exe"),"-NoProfile -NonInteractive -EncodedCommand "+encoded){CreateNoWindow=true,UseShellExecute=false,WindowStyle=ProcessWindowStyle.Hidden});
  }
 }
}

using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Web.Script.Serialization;

namespace Horizon {
 public static class CompactUpdate {
  public sealed class Manifest {
   public int format{get;set;} public string from{get;set;} public string to{get;set;}
   public string app{get;set;} public Dictionary<string,string> files{get;set;}
  }
  const string AppName="Rubi-Ka Horizon.exe";
  static bool Digest(string hash){return Regex.IsMatch(hash??"",@"\A[a-f0-9]{64}\z");}
  static string EnginePath(string root,string relative){
   if(string.IsNullOrEmpty(relative)||relative.Length>200||relative.Split('/').Any(p=>!Regex.IsMatch(p,@"\A[A-Za-z0-9_. -]+\z")||p.EndsWith(".")||p.EndsWith(" ")))
    throw new IOException("Invalid compact update path.");
   return SetupService.GuardUnder(root,Path.Combine(root,relative.Replace('/',Path.DirectorySeparatorChar)));
  }
  static void WriteFile(ZipArchiveEntry entry,string path,string expected,long limit){
   if(entry.Length<0||entry.Length>limit)throw new IOException("Invalid compact update entry length.");
   Directory.CreateDirectory(Path.GetDirectoryName(path));
   using(var input=entry.Open())using(var output=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None))input.CopyTo(output);
   if(new FileInfo(path).Length!=entry.Length||SetupService.Hash(path)!=expected)throw new IOException("Compact update integrity check failed.");
  }
  static void VerifyEngine(string root,Dictionary<string,string> files,CancellationToken cancel){
   foreach(var entry in files){cancel.ThrowIfCancellationRequested();string file=EnginePath(root,entry.Key);
    if(!File.Exists(file)||SetupService.Hash(file)!=entry.Value)throw new IOException("The staged engine failed verification for "+entry.Key+".");}
  }
  internal static string Prepare(string archive,string baseCore,string expectedBase,HorizonRelease release,CancellationToken cancel){
   if(SetupService.Hash(archive)!=release.CompactHash)throw new IOException("The compact update changed after download.");
   string updateRoot=Path.GetDirectoryName(archive);
   string appFolder=SetupService.GuardUnder(updateRoot,Path.Combine(updateRoot,"app-"+Guid.NewGuid().ToString("N")));
   string engineStage=null,engineRoot=null;
   try{
    using(var z=ZipFile.OpenRead(archive)){
     if(z.Entries.Count>8192||z.Entries.Sum(e=>e.Length)>1300000000L)throw new IOException("Compact update exceeds the expanded size limit.");
     var entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.OrdinalIgnoreCase);
     foreach(var item in z.Entries){if(entries.ContainsKey(item.FullName))throw new IOException("Duplicate compact update entry.");entries.Add(item.FullName,item);}
     ZipArchiveEntry info;
     if(!entries.TryGetValue("update.json",out info)||info.Length>4000000)throw new IOException("Missing compact update inventory.");
     Manifest manifest;
     using(var input=new StreamReader(info.Open(),Encoding.UTF8,true))manifest=new JavaScriptSerializer{MaxJsonLength=4000000}.Deserialize<Manifest>(input.ReadToEnd());
     if(manifest==null||manifest.format!=1||manifest.from!=expectedBase||!Digest(manifest.to)||!Digest(manifest.app)||manifest.files==null||manifest.files.Count==0||
        manifest.files.Count>8192||manifest.files.Values.Any(hash=>!Digest(hash))||manifest.files.Keys.Distinct(StringComparer.OrdinalIgnoreCase).Count()!=manifest.files.Count)
      throw new IOException("Unrecognized compact update inventory.");
     ZipArchiveEntry app;
     if(!entries.TryGetValue(AppName,out app))throw new IOException("Compact Horizon application is missing.");
     var allowed=new HashSet<string>(manifest.files.Keys.Select(p=>"engine/"+p),StringComparer.Ordinal);
     if(z.Entries.Any(e=>e.FullName!="update.json"&&e.FullName!=AppName&&!allowed.Contains(e.FullName)))throw new IOException("Unexpected compact update file.");
     string next=SetupService.EngineFolder(manifest.to);
     engineRoot=Path.GetDirectoryName(next);
     if(Directory.Exists(next))VerifyEngine(next,manifest.files,cancel);
     else {
      engineStage=SetupService.GuardUnder(engineRoot,Path.Combine(engineRoot,"staging-"+Guid.NewGuid().ToString("N")));
      Directory.CreateDirectory(engineStage);
      foreach(var pin in manifest.files){
       cancel.ThrowIfCancellationRequested();
       string dest=EnginePath(engineStage,pin.Key);ZipArchiveEntry changed;
       if(entries.TryGetValue("engine/"+pin.Key,out changed))WriteFile(changed,dest,pin.Value,512L*1024*1024);
       else{
        string source=EnginePath(baseCore,pin.Key);
        Directory.CreateDirectory(Path.GetDirectoryName(dest));File.Copy(source,dest);
        if(SetupService.Hash(dest)!=pin.Value)throw new IOException("The base setup files differ from the compact update.");
       }
      }
     }
     string exe=SetupService.GuardUnder(appFolder,Path.Combine(appFolder,AppName));
     WriteFile(app,exe,manifest.app,64L*1024*1024);
     using(var file=File.OpenRead(exe)){if(file.ReadByte()!=77||file.ReadByte()!=90)throw new IOException("Invalid compact application executable.");}
     if(engineStage!=null){
      try{Directory.Move(engineStage,next);}catch(IOException){if(!Directory.Exists(next))throw;VerifyEngine(next,manifest.files,cancel);SetupService.DeleteOwned(engineRoot,engineStage);}
      engineStage=null;
     }
     release.CompactExecutable=exe;release.CompactExecutableHash=manifest.app;return exe;
    }
   }catch{SetupService.DeleteOwned(updateRoot,appFolder);throw;}
   finally{if(engineStage!=null)SetupService.DeleteOwned(engineRoot,engineStage);}
  }
 }
}

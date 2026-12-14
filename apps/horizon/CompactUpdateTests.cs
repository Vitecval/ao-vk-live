using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace Horizon {
 internal static class CompactUpdateTests {
  static void Require(bool value,string message){if(!value)throw new InvalidOperationException(message);}
  static void Put(ZipArchive zip,string name,byte[] data){using(var output=zip.CreateEntry(name).Open())output.Write(data,0,data.Length);}
  public static void Run(string root){
   string scratch=Path.Combine(root,"compact-update-fixture");Directory.CreateDirectory(scratch);
   string original=Path.Combine(scratch,"original");Directory.CreateDirectory(original);
   string reused=Path.Combine(original,"common file.txt");File.WriteAllText(reused,"unchanged artwork fixture");
   string renderer=Path.Combine(scratch,"renderer.dll");File.WriteAllText(renderer,"new renderer fixture");
   string app=Path.Combine(scratch,"app.exe");File.WriteAllBytes(app,new byte[]{77,90,1,2,3});
   string from=new string('a',64),to=new string('b',64);
   var manifest=new CompactUpdate.Manifest{format=1,from=from,to=to,app=SetupService.Hash(app),files=new Dictionary<string,string>{{"common file.txt",SetupService.Hash(reused)},{"renderer.dll",SetupService.Hash(renderer)}}};
   var json=new JavaScriptSerializer();
   string package=Path.Combine(scratch,"update.zip");
   using(var z=ZipFile.Open(package,ZipArchiveMode.Create)){
    Put(z,"update.json",Encoding.UTF8.GetBytes(json.Serialize(manifest)));Put(z,"Rubi-Ka Horizon.exe",File.ReadAllBytes(app));Put(z,"engine/renderer.dll",File.ReadAllBytes(renderer));
   }
   var release=new HorizonRelease{CompactHash=SetupService.Hash(package)};
   string prepared=CompactUpdate.Prepare(package,original,from,release,CancellationToken.None);
   Require(File.Exists(prepared)&&SetupService.Hash(prepared)==manifest.app,"Compact app verification failed.");
   Require(File.ReadAllText(Path.Combine(SetupService.EngineFolder(to),"common file.txt"))==File.ReadAllText(reused),"Compact update changed a shared file.");
   Require(File.ReadAllText(Path.Combine(SetupService.EngineFolder(to),"renderer.dll"))==File.ReadAllText(renderer),"Compact update omitted a new renderer.");
   manifest.to=new string('c',64);
   string bad=Path.Combine(scratch,"corrupt.zip");
   using(var z=ZipFile.Open(bad,ZipArchiveMode.Create)){
    Put(z,"update.json",Encoding.UTF8.GetBytes(json.Serialize(manifest)));Put(z,"Rubi-Ka Horizon.exe",File.ReadAllBytes(app));Put(z,"engine/renderer.dll",new byte[]{1});
   }
   bool rejected=false;try{CompactUpdate.Prepare(bad,original,from,new HorizonRelease{CompactHash=SetupService.Hash(bad)},CancellationToken.None);}catch(IOException){rejected=true;}
   Require(rejected&&!Directory.Exists(SetupService.EngineFolder(manifest.to)),"A corrupt compact update created a live engine.");

   string work=Path.Combine(scratch,"downloads"),folder=Path.Combine(work,"Rubi-Ka Horizon r59 full"),cache=Path.Combine(folder,".ao-vk-downloads");
   Directory.CreateDirectory(cache);File.WriteAllText(Path.Combine(folder,".horizon-owned"),"Rubi-Ka Horizon r59 full");
   string owned=Path.Combine(cache,"horizon-source-textures-001.zip"),modified=Path.Combine(cache,"horizon-source-textures-002.zip");
   File.WriteAllBytes(owned,new byte[]{1,2,3});File.WriteAllBytes(modified,new byte[]{4,5,6});
   string hash=SetupService.Hash(owned);
   var pins=new[]{new SetupService.MaterialArchivePin{name=Path.GetFileName(owned),bytes=3,sha256=hash},new SetupService.MaterialArchivePin{name=Path.GetFileName(modified),bytes=3,sha256=hash}};
   Require(SetupService.ClearMaterialDownloads(work,(m,p)=>{},pins)==3&&!File.Exists(owned)&&File.Exists(modified),"Archive cleanup did not preserve a modified download.");
   File.WriteAllText(Path.Combine(root,"COMPACT-AND-DOWNLOAD-TESTS.txt"),"Compact application and renderer staged, changed bytes rejected, saved downloads cleared safely.");
  }
 }
}

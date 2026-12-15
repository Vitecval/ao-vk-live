using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;
using System.Threading.Tasks;

namespace Horizon {
 public static class SelfTests {
  static readonly List<string> Passed=new List<string>();
  static void Check(bool value,string message){if(!value)throw new Exception(message);Passed.Add(message);}
  public static Task Tray(string root){return MainWindow.TrayPreferenceChecks(root);}
  public static void Run(string root){
   PresetTests.Run(root);
   CompactUpdateTests.Run(root);
   var activity=new SetupActivity();var start=new DateTime(2026,11,16,0,0,0,DateTimeKind.Utc);
   activity.Start("Reading interrupted update record",start);
   Check(activity.Timing(start.AddSeconds(12))=="Elapsed 0:12 · Estimated time to finish this step calculating…","Setup displays elapsed time while estimating an unmeasured step");
   activity.Report("Restoring previous installation: 0 / 80",-1,start.AddSeconds(13));
   activity.Report("Restoring previous installation: 20 / 80",-1,start.AddSeconds(23));
   Check(activity.Message.Contains("20 / 80")&&activity.Percent==25&&activity.Timing(start.AddSeconds(26)).EndsWith("0:27"),"Recovery counts drive the progress bar and a step estimate");
   activity.Report("Removing verified files: 1,000 / 2,000",-1,start.AddSeconds(45));
   Check(activity.Percent==50&&activity.Timing(start.AddSeconds(46)).EndsWith("calculating…"),"A different operation phase starts a separate estimate");
   activity.Report("Removing verified files: 1,100 / 2,000",-1,start.AddSeconds(49));
   Check(activity.Timing(start.AddSeconds(50)).EndsWith("0:35"),"A resumed step estimates from the first observed count instead of beginning at zero");
   activity.Stop(start.AddSeconds(50));Check(activity.Timing(start.AddMinutes(5))=="Elapsed 0:50","Completed setup timing stops advancing");
   activity.Start("Checking saved setup files",start.AddMinutes(6));
   Check(activity.Timing(start.AddMinutes(6)).StartsWith("Elapsed 0:00")&&activity.Timing(start.AddMinutes(6)).EndsWith("calculating…"),"Retry clears the earlier attempt's elapsed time and estimate");
   Check(activity.Timing(start.AddMinutes(7)).Contains("waiting for progress"),"An unreported step stops implying that it has a measured completion time");
   activity.Report("Downloading HD artwork: connecting...",0,start.AddMinutes(8));
   activity.Report("Downloading HD artwork: 1.0 / 2.0 MiB (50%)",50,start.AddMinutes(8).AddSeconds(10));
   Check(activity.Timing(start.AddMinutes(8).AddSeconds(11)).EndsWith("0:09"),"Parallel download progress can use the aggregate percentage");
   activity.Report("Preparing HDR and post-process cache: sample frame 2 of 8",-1,start.AddMinutes(9));
   Check(activity.Percent==25&&activity.Timing(start.AddMinutes(9)).EndsWith("calculating…"),"Graphics validation samples report measurable progress where available");
   var releaseVersion=Version.Parse(SetupService.Version);
   var fileVersion=releaseVersion.Revision<0?SetupService.Version+".0":SetupService.Version;
   Check(System.Diagnostics.FileVersionInfo.GetVersionInfo(SetupService.ExePath).FileVersion==fileVersion,"Windows file version matches the app release");
   var catalog=Catalog.Load();Check(catalog.settings.Count>=200,"Catalog exports every visible renderer setting");
   Check(catalog.presets.Select(p=>p.DisplayName).SequenceEqual(new[]{"Original","Low","Medium","High","High (Upscaled)","Ultra","Ultra (Upscaled)"}),"Graphics quality tiers and their upscaled variants in order");
   Check(catalog.presets.All(p=>!p.values.ContainsKey("RVK_VisualStyle")&&!p.values.ContainsKey("RVK_StylePower")),"Quality presets preserve the selected visual style and strength");
   var low=catalog.presets.Single(p=>p.name=="Low").values;
   Check(low["RVK_FarScenery"]==0&&low["RVK_HDGround"]==0&&low["RVK_PbrSsr"]==0&&low["RVK_GrassDist"]<30&&low["RVK_WeatherOn"]==1&&low["RVK_ModernTex"]==2,"Low keeps modern textures, nearby grass and weather within lighter rendering budgets");
   Check(new[]{"Low","Medium","High","Ultra"}.Select(name=>catalog.presets.Single(p=>p.name==name).values["RVK_PtShadows"]).SequenceEqual(new[]{2d,5d,10d,16d}),"Local shadow budgets increase with graphics quality");
   Check(low["RVK_TerraBlend"]==catalog.presets.Single(p=>p.name=="Medium").values["RVK_TerraBlend"],"Low and Medium use the same terrain tile palette");
   foreach(string quality in new[]{"High","Ultra"}){
    var normal=catalog.presets.Single(p=>p.name==quality).values;
    var upscaled=catalog.presets.Single(p=>p.name==quality+" Upscaled").values;
    Check(upscaled["RVK_RenderScale"]==75&&upscaled["RVK_Upscaler"]==2&&upscaled["RVK_FrameGen"]==0&&
     normal.All(entry=>entry.Key=="RVK_RenderScale"||entry.Key=="RVK_Upscaler"||upscaled[entry.Key]==entry.Value),quality+" Upscaled changes render resolution and upscaler only");
   }
   Check(catalog.settings.Single(s=>s.key=="RVK_Upscaler").Options().Select(o=>o.Label).SequenceEqual(new[]{"Built-in TAA","AMD FSR 2.2","AMD FSR 3.1"}),"Upscalers have names in the display category");
   Check(catalog.OptionsInHierarchy().Select(s=>s.Category).Distinct().Take(4).SequenceEqual(new[]{"General","Display & performance","World & distance","Terrain & rocks"}),"App category order follows in-game graphics options");
   var distantGrass=catalog.settings.Single(s=>s.key=="RVK_GrassFar");
   Check(distantGrass.type==0&&distantGrass.parent=="RVK_GrassOn"&&distantGrass.defaultValue==0&&distantGrass.Quick,"Distant grass is available with ground grass and preserves existing settings");
   Check(catalog.presets.Where(p=>p.name.StartsWith("Ultra")).All(p=>p.values[distantGrass.key]==1)&&catalog.presets.Where(p=>!p.name.StartsWith("Ultra")).All(p=>!p.values.ContainsKey(distantGrass.key)||p.values[distantGrass.key]==0),"Only the Ultra presets enable distant grass by default");
   var tips=catalog.settings.Single(s=>s.key=="RVK_InstantTips");
   Check(tips.type==0&&tips.defaultValue==0&&tips.section=="General"&&tips.Title=="Instant tooltips"&&tips.Quick&&tips.help=="Show item and interface tooltips without the usual hover delay.","Instant tooltips is a visible default-off General checkbox with exact native-interface help");
   Check(catalog.presets.All(p=>!p.values.ContainsKey(tips.key)),"Graphics presets preserve the tooltip preference");
   var dayCycle=catalog.settings.Single(s=>s.key=="RVK_DayCycle");
   Check(dayCycle.Title=="Sunlight"&&dayCycle.Options().Count==2&&dayCycle.Options().Single(o=>o.Value==0).Label=="Original"&&dayCycle.Options().Single(o=>o.Value==2).Label=="Enhanced Daylight (happier)","Sunlight presents the two named player choices");
   Check(dayCycle.Normalize(0)==0&&dayCycle.Normalize(2)==2,"Sunlight selections serialize without clamping");
   Check(KeybindHelp.All.Length>=45&&KeybindHelp.All.All(k=>k.Keys.Length>0&&k.Title.Length>0&&k.Description.Length>0),"Keybinds provide searchable explanations for graphics, options, diagnostics, camera and console controls");
   Check(catalog.settings.Single(s=>s.key=="RVK_VividTone").defaultValue==0&&catalog.presets.All(p=>!p.values.ContainsKey("RVK_VividTone")),"Vivid Tone is off by default and presets preserve the user's choice");
   Check(catalog.settings.Single(s=>s.key=="RVK_VividAmt").defaultValue==.5,"Vivid Tone overall strength defaults to 0.5");
   Check(catalog.settings.Select(x=>x.key).Distinct().Count()==catalog.settings.Count,"Settings keys are unique");
   foreach(var s in catalog.settings){try{s.Normalize(s.defaultValue);}catch(Exception ex){throw new Exception("Invalid default for "+s.key,ex);}if(s.type==3)Check(s.Options().Count>0,"Choices: "+s.key);}
   Check(catalog.presets[0].values["RVK_Enhance"]==0,"Original preset keeps the original rendering budget");
   Check(catalog.presets.All(p=>!p.values.ContainsKey("RVK_ZoneClick")),"Presets preserve the click-to-continue preference");
   var art=catalog.settings.Single(s=>s.key=="RVK_CharacterStyle");
   Check(art.Quick&&catalog.settings.Single(s=>s.key=="RVK_AutoMat").Quick,"Character materials and artwork appear in common settings");
   Check(art.defaultValue==0&&art.Options().Select(o=>o.Label).SequenceEqual(new[]{"Standard Enhanced","Reworked"}),"Artwork labels preserve the standard default");
   Check(catalog.presets.All(p=>!p.values.ContainsKey("RVK_CharacterStyle")),"Presets preserve the character artwork preference");
   string client=Path.Combine(root,"AO [personal] O'Brien 测试");Directory.CreateDirectory(client);File.WriteAllText(Path.Combine(client,"randy31.dll"),"dummy never loaded");File.WriteAllText(Path.Combine(client,"AnarchyOnline.exe"),"dummy never executed");
   var store=new SettingsStore(client,catalog.settings);string ini=store.IniPath;
   var beforeFirstLaunch=new SettingsStore(client,catalog.settings);
   beforeFirstLaunch.Save(new Dictionary<string,double>{{"RVK_InstantTips",1}});
   Check(new SettingsStore(client,catalog.settings).Read()["RVK_InstantTips"]=="1","Instant tooltips survives reopening Horizon settings");
   beforeFirstLaunch.Save(new Dictionary<string,double>{{"RVK_InstantTips",0}});
   Check(new SettingsStore(client,catalog.settings).Read()["RVK_InstantTips"]=="0","Normal tooltip delay can be restored and saved");
   beforeFirstLaunch.Save(new Dictionary<string,double>{{"RVK_ZoneScreen",1},{"RVK_ZoneClick",0}});
   Check(beforeFirstLaunch.Read()["RVK_ZoneScreen"]=="1"&&beforeFirstLaunch.Read()["RVK_ZoneClick"]=="0","Zoning enabled before the first AO launch is saved in the Renderer section");
   string original="; personal café 测试\r\n[Renderer]\r\nRVK_GrassDist=80\r\nRVK_ZoneClick=1\r\nPersonalUnknown=17\r\n[Particles]\r\nTemplates=1,2,3\r\n[Personal]\r\nName=客户\r\n";File.WriteAllText(ini,original,Encoding.Unicode);
   store.Save(new Dictionary<string,double>{{"RVK_GrassDist",73}});
   Check(store.Read()["RVK_GrassDist"]=="73","Writes survive literal and Unicode paths");
   string after=File.ReadAllText(ini);Check(after.Contains("PersonalUnknown=17")&&after.Contains("Templates=1,2,3")&&after.Contains("Name=客户")&&after.Contains("personal café"),"Unrelated keys, sections, Unicode and comments survive");
   store.Undo();Check(store.Read()["RVK_GrassDist"]=="80","Undo restores the previous setting");
   foreach(var p in catalog.presets){store.Save(p.values);Check(store.Read()["RVK_ZoneClick"]=="1","Preset preserves personal click preference: "+p.name);store.Undo();}
   string before=File.ReadAllText(ini);try{store.Save(new Dictionary<string,double>{{"RVK_GrassDist",double.NaN}});throw new Exception("NaN accepted");}catch(ArgumentException){}Check(before==File.ReadAllText(ini),"Invalid numbers leave the file unchanged");
   try{store.Save(new Dictionary<string,double>{{"Not_A_Setting",1}});throw new Exception("Unknown key accepted");}catch(ArgumentException){}Check(before==File.ReadAllText(ini),"Unknown settings cannot be written");
   store.Save(new Dictionary<string,double>{{"RVK_GrassDist",72}});var other=new SettingsStore(client,catalog.settings);other.Save(new Dictionary<string,double>{{"RVK_GrassDist",71}});
   try{store.Undo();throw new Exception("Undo overwrote a newer change");}catch(IOException){}Check(store.Read()["RVK_GrassDist"]=="71","Undo refuses to overwrite a newer external setting");
   before=File.ReadAllText(ini);try{SetupService.GuardUnder(root,Path.GetFullPath(Path.Combine(root,"..","elsewhere")));throw new Exception("Escaping path accepted");}catch(IOException){}Check(before==File.ReadAllText(ini),"Setup path traversal is rejected");
   Check(SetupService.UsesSelectedFolder(client,Path.Combine(client,"AnarchyOnline.exe")),"Setup identifies the selected running client");
   Check(!SetupService.UsesSelectedFolder(client,Path.Combine(client+" other","AnarchyOnline.exe")),"Setup does not confuse a sibling AO installation with the selected folder");
   Check(SetupService.UsesSelectedFolder(client.ToUpperInvariant(),Path.Combine(client,"Anarchy.exe")),"The selected-client guard respects Windows path casing");
   string cleanup=Path.Combine(root,"cleanup-fixture"),cacheFolder=Path.Combine(cleanup,"art");
   Directory.CreateDirectory(cacheFolder);File.WriteAllText(Path.Combine(cacheFolder,"old.png"),"expanded");File.WriteAllText(Path.Combine(cacheFolder,"personal.png"),"keep");
   var cleanupProgress=new List<int>();
   SetupService.CleanExpandedArtwork(cleanup,"art/old.png\nart/missing.png\nmissing/missing.png",(message,percent)=>cleanupProgress.Add(percent));
   Check(!File.Exists(Path.Combine(cacheFolder,"old.png"))&&File.Exists(Path.Combine(cacheFolder,"personal.png"))&&cleanupProgress.SequenceEqual(new[]{0,100}),"Cleanup counts actual expanded files and preserves unrelated files");
   cleanupProgress.Clear();SetupService.CleanExpandedArtwork(cleanup,"art/old.png\nart/missing.png",(message,percent)=>cleanupProgress.Add(percent));
   Check(cleanupProgress.Count==0,"Missing temporary artwork produces no misleading cleanup stage");
   var lite=new JavaScriptSerializer{MaxJsonLength=32000000}.Deserialize<Dictionary<string,object>>(App.ResourceText("lite-manifest.json"));
   Check(!lite.ContainsKey("materialDownload")&&!lite.ContainsKey("materialParts"),"Lite has no separate texture downloads");
   var full=new JavaScriptSerializer{MaxJsonLength=32000000}.Deserialize<Dictionary<string,object>>(App.ResourceText("full-manifest.json"));
   var parts=((System.Collections.IList)full["materialParts"]).Cast<Dictionary<string,object>>().ToList();
   if(full.ContainsKey("materialDelivery")){
    var names=parts.SelectMany(p=>((System.Collections.IList)p["files"]).Cast<string>()).ToList();
    Check((string)full["materialDelivery"]=="source-png-v1"&&names.Count==49495&&names.Distinct().Count()==names.Count&&names.All(p=>p.EndsWith(".png",StringComparison.Ordinal)),"Full downloads every official source texture with one copy of each path");
    Check(names.Count(p=>p.StartsWith("randy-vk/packs/ao-penumbra-078/"))==3516&&names.Count(p=>p.StartsWith("randy-vk/packs/ao-reworked-characters/"))==1940,"Full keeps the complete reviewed environment and character overlays");
    Check(new[]{lite,full}.All(m=>Convert.ToBoolean(m["localMaterialCache"])&&!m.ContainsKey("preparedMaterials")&&
     ((Dictionary<string,object>)m["assets"]).Keys.All(p=>!p.StartsWith("randy-vk/cache/materials/"))),"Both editions prepare materials locally without downloading any cooked payloads");
   }else{
    Check(parts.Count==21&&parts.Count(p=>!p.ContainsKey("sourceVersion"))==19,"Legacy Full identifies its 21 pinned companion archives");
   }
   string appDir=Path.Combine(root,"Installed Horizon"),shortcut=Path.Combine(root,"Horizon test.lnk");
   string installed=SetupService.InstallAppAt(appDir,shortcut,false);Check(SetupService.Hash(installed)==SetupService.Hash(SetupService.ExePath),"App installation preserves every bundled EXE byte");
   SetupService.InstallAppAt(appDir,shortcut,false);Check(File.Exists(shortcut)&&File.Exists(Path.Combine(appDir,"horizon-install.json")),"Repeated app installation keeps a valid shortcut and ownership record");
   File.WriteAllText(installed,"personal modified application");try{SetupService.InstallAppAt(appDir,shortcut,false);throw new Exception("Modified app overwritten");}catch(IOException){}Check(File.ReadAllText(installed)=="personal modified application","Application install preserves a modified existing file");
   File.WriteAllText(Path.Combine(root,"TEST-RESULTS.json"),new JavaScriptSerializer().Serialize(new{result="passed",checks=Passed,retailClientsChanged=false}));
  }
  public static async Task Setup(string root,string stock){
   var j=new JavaScriptSerializer{MaxJsonLength=32000000};var lite=j.Deserialize<Dictionary<string,object>>(App.ResourceText("lite-manifest.json"));
   string client=Path.Combine(root,"AO isolated setup fixture");Directory.CreateDirectory(client);
   foreach(var p in (Dictionary<string,object>)lite["client"]){string source=Path.Combine(stock,p.Key);if(SetupService.Hash(source)!=(string)p.Value)throw new Exception("Stock fixture differs: "+p.Key);File.Copy(source,Path.Combine(client,p.Key),true);}
   if(lite.ContainsKey("nativeAudio"))foreach(Dictionary<string,object> sound in (System.Collections.IEnumerable)lite["nativeAudio"]){string relative=Path.Combine("cd_image","sound",((string)sound["path"]).Replace('/',Path.DirectorySeparatorChar));string source=SetupService.GuardUnder(stock,Path.Combine(stock,relative));if(SetupService.Hash(source)!=(string)sound["originalSha256"])throw new Exception("Stock audio fixture differs: "+relative);string target=SetupService.GuardUnder(client,Path.Combine(client,relative));Directory.CreateDirectory(Path.GetDirectoryName(target));File.Copy(source,target,true);}
   File.WriteAllText(Path.Combine(client,"AnarchyOnline.exe"),"dummy never executed");File.WriteAllText(Path.Combine(client,"Anarchy.exe"),"dummy never executed");File.WriteAllText(Path.Combine(client,"randy-vk.ini"),"Personal=73");File.WriteAllText(Path.Combine(client,"personal.txt"),"preserve");
   Action<string,int> report=(m,p)=>File.AppendAllText(Path.Combine(root,"setup-test.log"),m+Environment.NewLine);
   string wrapper=Path.Combine(client,"ddraw.dll");File.WriteAllText(wrapper,"fixture third-party graphics wrapper");
   bool conflict=false;
   try{await SetupService.Run("Install",client,"lite",report,true);}
   catch(IOException ex){conflict=ex.Message.Contains("dgVoodoo2")&&ex.Message.Contains("uninstall the existing wrapper");}
   if(!conflict||Directory.Exists(Path.Combine(root,"engine"))||File.ReadAllText(wrapper)!="fixture third-party graphics wrapper")
    throw new Exception("The installer failed to preserve the other mod or stopped too late.");
   File.Delete(wrapper);
   string randy=Path.Combine(client,"randy31.dll");byte[] stockRandy=File.ReadAllBytes(randy);
   File.WriteAllText(randy,"unsupported renderer fixture");
   bool unsupported=false;
   try{await SetupService.Run("Install",client,"full",report,true);}
   catch(IOException ex){unsupported=ex.Message.Contains("Unsupported or modified randy31.dll")&&ex.Message.Contains("official AO launcher");}
   if(!unsupported||Directory.Exists(Path.Combine(root,"engine"))||File.Exists(Path.Combine(client,"ao-vk.dll")))throw new Exception("Unsupported client validation did not stop before setup preparation.");
   File.WriteAllBytes(randy,stockRandy);
   string litePackage=Path.Combine(SetupService.PackageRoot,"Rubi-Ka Horizon r59 lite"),cachedScript=Path.Combine(litePackage,"install-live.ps1");
   foreach(string action in new[]{"Install","Update","Repair","Uninstall"}){
    if(action=="Update")File.WriteAllText(cachedScript,"old cached installer fixture; never execute");
    await SetupService.Run(action,client,"lite",report,true);
    if(lite.ContainsKey("nativeAudio"))foreach(Dictionary<string,object> sound in (System.Collections.IEnumerable)lite["nativeAudio"]){string target=Path.Combine(client,"cd_image","sound",((string)sound["path"]).Replace('/',Path.DirectorySeparatorChar));if(SetupService.Hash(target)!=(string)sound[action=="Uninstall"?"originalSha256":"sha256"])throw new Exception("Gameplay sound lifecycle failed: "+target);}
    if(action=="Update"&&!Directory.GetFiles(litePackage,"install-live.ps1.previous-*").Any(p=>File.ReadAllText(p)=="old cached installer fixture; never execute"))throw new Exception("Update did not refresh and preserve the older cached installer.");
   }
   if(File.Exists(Path.Combine(client,"ao-vk.dll"))||File.ReadAllText(Path.Combine(client,"randy-vk.ini"))!="Personal=73"||File.ReadAllText(Path.Combine(client,"personal.txt"))!="preserve")throw new Exception("Uninstall or personal file preservation failed.");
   await SetupService.Run("Reset settings",client,"lite",report,true);
   if(File.Exists(Path.Combine(client,"randy-vk.ini")))throw new Exception("Settings reset failed.");
   await SetupService.Run("Install",client,"lite",report,true);
   var seeded=new SettingsStore(client,Catalog.Load().settings);var ultra=Catalog.Load().presets.Single(p=>p.name=="Ultra");var fresh=seeded.Read();foreach(var option in ultra.values){string value;if(!fresh.TryGetValue(option.Key,out value)||double.Parse(value,System.Globalization.CultureInfo.InvariantCulture)!=option.Value)throw new Exception("Fresh Ultra preset differs: "+option.Key);}if(seeded.FirstInstallPreset!="Ultra")throw new Exception("Fresh preset marker missing.");
   await SetupService.Run("Uninstall",client,"lite",report,true);await SetupService.Run("Reset settings",client,"lite",report,true);
   var packages=Path.Combine(SetupService.PackageRoot,"Rubi-Ka Horizon r59 lite");if(Directory.Exists(Path.Combine(packages,".ao-vk-downloads")))throw new Exception("Lite created a texture download cache.");
   await SetupService.Run("Reset settings",client,"full",report,true);
   var full=JsonFull();var first=(Dictionary<string,object>)((System.Collections.IList)full["materialParts"])[0];
   string fullPackage=Path.Combine(SetupService.PackageRoot,"Rubi-Ka Horizon r59 full"),cache=Path.Combine(fullPackage,".ao-vk-downloads");Directory.CreateDirectory(cache);
   string partial=Path.Combine(cache,(string)first["name"]+".partial");File.WriteAllText(partial,"resumable test data");
   string unknown=Path.Combine(fullPackage,"personal-cache-note.txt");File.WriteAllText(unknown,"preserve note");
   await SetupService.Run("Reset settings",client,"full",report,true);
   if(File.ReadAllText(partial)!="resumable test data"||File.ReadAllText(unknown)!="preserve note")throw new Exception("Full resumable data or unrelated files were removed.");
   File.WriteAllText(Path.Combine(root,"SETUP-TEST-RESULTS.json"),j.Serialize(new{result="passed",bundledExe=true,actions=new[]{"install","update","repair","uninstall","reset"},personalFilesPreserved=true,liteDownloads=false,retailClientsChanged=false}));
  }
  static Dictionary<string,object> JsonFull(){return new JavaScriptSerializer{MaxJsonLength=32000000}.Deserialize<Dictionary<string,object>>(App.ResourceText("full-manifest.json"));}
 }
}

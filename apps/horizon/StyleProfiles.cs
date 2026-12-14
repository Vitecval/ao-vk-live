using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Web.Script.Serialization;
namespace Horizon {
 public sealed class SavedLook {public string Name{get;set;}public Dictionary<string,double> Values{get;set;}public override string ToString(){return StyleProfiles.BuiltInName(Name)?Name+" (saved)":Name;}}
 public sealed class StyleProfiles {
  readonly string path,selectionPath;Dictionary<string,string> selected=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);public List<SavedLook> Looks{get;private set;}=new List<SavedLook>();
  static readonly HashSet<string> sections=new HashSet<string>{"Lighting","Sunlight","Colour grading","Vivid Tone"};
  static readonly HashSet<string> extras=new HashSet<string>{"RVK_VisualStyle","RVK_StylePower","RVK_BloomOn","RVK_Bloom","RVK_BloomThr","RVK_BloomWide","RVK_NeonSat","RVK_SoftHi","RVK_NightOn","RVK_NightGlow","RVK_MoonOn","RVK_MoonLight","RVK_VolOn","RVK_Volume","RVK_VolHaze","RVK_VolShafts","RVK_FarHaze","RVK_HazeMode","RVK_HazeStart","RVK_HazeEnd","RVK_SsrOn","RVK_Ssr","RVK_SsrWater","RVK_SsrGloss","RVK_SsrWet","RVK_WaterSheen","RVK_WaterSpark","RVK_Exposure"};
  public static bool Includes(Setting s){return sections.Contains(s.section)||extras.Contains(s.key);}
  public StyleProfiles(string root){path=Path.Combine(root,"looks.json");selectionPath=Path.Combine(root,"look-selection.json");SetupService.CheckDirectorySafety(root);
   if(File.Exists(selectionPath)){if((File.GetAttributes(selectionPath)&FileAttributes.ReparsePoint)!=0||new FileInfo(selectionPath).Length>1000000)throw new IOException("Saved look selections could not be opened safely.");var previous=new JavaScriptSerializer().Deserialize<Dictionary<string,string>>(File.ReadAllText(selectionPath));if(previous==null||previous.Count>1000)throw new IOException("Saved look selections could not be read.");selected=new Dictionary<string,string>(previous,StringComparer.OrdinalIgnoreCase);}
   if(!File.Exists(path))return;
   if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0||new FileInfo(path).Length>1000000)throw new IOException("Saved looks could not be opened safely.");
   var read=new JavaScriptSerializer().Deserialize<List<SavedLook>>(File.ReadAllText(path));
   if(read==null||read.Count>100||read.Any(x=>x==null||!ValidName(x.Name)||x.Values==null||x.Values.Count>2000||x.Values.Any(v=>double.IsNaN(v.Value)||double.IsInfinity(v.Value)))||read.Select(x=>x.Name.ToLowerInvariant()).Distinct().Count()!=read.Count)throw new IOException("Saved looks could not be read. The original file has been kept.");Looks=read;
  }
  public string Selected(string client){string value;return selected.TryGetValue(Path.GetFullPath(client),out value)&&Looks.Any(x=>x.Name==value)?value:null;}
  public void Select(string client,string name){var next=new Dictionary<string,string>(selected,StringComparer.OrdinalIgnoreCase);if(name==null)next.Remove(Path.GetFullPath(client));else{if(!Looks.Any(x=>x.Name==name))throw new ArgumentException("Choose an existing look.");next[Path.GetFullPath(client)]=name;}Write(selectionPath,new JavaScriptSerializer().Serialize(next));selected=next;}
  static void Write(string file,string body){string temp=file+"."+Guid.NewGuid().ToString("N")+".tmp";try{File.WriteAllText(temp,body);if(File.Exists(file))File.Replace(temp,file,null);else File.Move(temp,file);}finally{if(File.Exists(temp))File.Delete(temp);}}
  static bool ValidName(string name){return !string.IsNullOrWhiteSpace(name)&&name.Length<=60&&!name.Any(char.IsControl)&&name!="Horizon"&&name!="Cyberpunk";}
  internal static bool BuiltInName(string name){return OptionPresentation.Choices("RVK_VisualStyle").Any(choice=>choice.Label.Equals(name,StringComparison.OrdinalIgnoreCase));}
  public Dictionary<string,double> Values(SavedLook look,Catalog catalog){return catalog.settings.Where(Includes).Where(s=>look.Values.ContainsKey(s.key)).ToDictionary(s=>s.key,s=>s.Normalize(look.Values[s.key]));}
  public SavedLook Save(string name,Catalog catalog,string replacing=null){
   name=(name??"").Trim();if(!ValidName(name)||(BuiltInName(name)&&!name.Equals(replacing,StringComparison.OrdinalIgnoreCase)))throw new ArgumentException("Choose a different name for your own look.");
   if(Looks.Any(x=>x.Name.Equals(name,StringComparison.OrdinalIgnoreCase)&&x.Name!=replacing))throw new ArgumentException("That look already exists. Select it before saving changes, or use a different name.");
   var value=new SavedLook{Name=name,Values=catalog.settings.Where(Includes).ToDictionary(s=>s.key,s=>s.Normalize(s.Value))};
   var next=Looks.Where(x=>x.Name!=replacing).Concat(new[]{value}).ToList();Write(path,new JavaScriptSerializer().Serialize(next));Looks=next;return value;
  }
 }
}

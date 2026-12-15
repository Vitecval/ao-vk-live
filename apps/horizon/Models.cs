using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.Linq;
using System.Web.Script.Serialization;

namespace Horizon {
 public sealed class EditionBrush:System.Windows.Data.IValueConverter {
  public object Convert(object value,Type target,object parameter,CultureInfo culture){return new System.Windows.Media.SolidColorBrush(value is bool b&&b?System.Windows.Media.Color.FromRgb(200,172,124):System.Windows.Media.Color.FromRgb(73,96,103));}
  public object ConvertBack(object value,Type target,object parameter,CultureInfo culture){throw new NotSupportedException();}
 }
 public class Catalog {
  public int rendererRevision{get;set;} public List<Setting> settings{get;set;} public List<Preset> presets{get;set;}
  public static Catalog Load(){return new JavaScriptSerializer{MaxJsonLength=4000000}.Deserialize<Catalog>(App.ResourceText("settings.json"));}
  public List<Setting> OptionsInHierarchy(){
   var visible=settings.Where(s=>s.VisibleInOptions).OrderBy(s=>s.menuCategoryOrder).ThenBy(s=>s.menuRowOrder).ToList();var byKey=visible.ToDictionary(s=>s.key);
   Func<Setting,bool> hasParent=s=>!string.IsNullOrEmpty(s.OptionParent)&&byKey.ContainsKey(s.OptionParent)&&byKey[s.OptionParent].Category==s.Category;
   var children=visible.Where(hasParent).ToLookup(s=>s.OptionParent);var rows=new List<Setting>();var visited=new HashSet<string>();
   Action<Setting,int> add=null;add=(setting,depth)=>{if(!visited.Add(setting.key))return;setting.OptionDepth=depth;rows.Add(setting);foreach(var child in children[setting.key])add(child,depth+1);};
   foreach(string category in visible.Select(s=>s.Category).Distinct()){
    foreach(var root in visible.Where(s=>s.Category==category&&!hasParent(s)))add(root,0);
    // Keep every option reachable even if future metadata contains a parent cycle.
    foreach(var remaining in visible.Where(s=>s.Category==category))add(remaining,0);
   }
   foreach(var row in rows){Setting owner;row.ParentTitle=!string.IsNullOrEmpty(row.OptionParent)&&byKey.TryGetValue(row.OptionParent,out owner)?owner.Title:"";}return rows;
  }
  public void UpdateOptionGuides(List<Setting> shown){
   var indices=shown.Select((setting,index)=>new{setting.key,index}).ToDictionary(x=>x.key,x=>x.index);
   var guides=shown.ToDictionary(s=>s.key,s=>new List<OptionGuide>());
   for(int start=0;start<shown.Count;start++){
    var parent=shown[start];var children=shown.Where(s=>s.OptionParent==parent.key&&s.Category==parent.Category&&indices[s.key]>start).ToList();
    if(children.Count==0)continue;
    int end=children.Max(s=>indices[s.key]);
    for(int i=start;i<=end;i++)guides[shown[i].key].Add(new OptionGuide{Depth=parent.OptionDepth,StartsHere=i==start,EndsHere=i==end,Branch=shown[i].OptionParent==parent.key});
   }
   foreach(var setting in settings){List<OptionGuide> segments;setting.OptionGuides=guides.TryGetValue(setting.key,out segments)?segments:new List<OptionGuide>();}
  }
 }
 public sealed class OptionGuide {public int Depth;public bool StartsHere,EndsHere,Branch;}
 public class Preset {
  public string name{get;set;} public string label{get;set;} public string customId{get;set;} public Dictionary<string,double> values{get;set;}
  [ScriptIgnore] public string DisplayName {get{return label??name;}}
  public string Description {get {
   if(!string.IsNullOrEmpty(customId))return "Your saved graphics settings.";
   switch(name){
    case "Original":return "AO’s original materials, lighting and scenery. Choose Cyberpunk for a colour grade and glow.";
    case "Low":return "Modern textures and weather, nearby grass, and shorter shadows. For entry-level GPUs and multiboxing.";
    case "Medium":return "More grass, richer foliage and longer shadows. For midrange GPUs.";
    case "High":return "Full-detail ground and richer lighting, with shorter scenery and grass ranges than Ultra. For faster GPUs.";
    case "Ultra":return "Maximum scenery and grass distance, plus the most detailed shadows and effects.";
    case "High Upscaled":return "High settings with AMD FSR 3.1 upscaling from 75% render resolution.";
    case "Ultra Upscaled":return "Ultra settings with AMD FSR 3.1 upscaling from 75% render resolution.";
    default:return "";
   }
  }}
  public override string ToString(){return DisplayName+(string.IsNullOrEmpty(customId)?"":" (Custom)");}
 }
 public class Choice {public double Value{get;set;} public string Label{get;set;}public override string ToString(){return Label;}}
 public class Setting:INotifyPropertyChanged {
  public string key{get;set;}public string label{get;set;}public string section{get;set;}public int type{get;set;}
  public double min{get;set;}public double max{get;set;}public double step{get;set;}public double defaultValue{get;set;}
  public string parent{get;set;}public string choices{get;set;}public string help{get;set;}
  public string menuCategory{get;set;} public int menuCategoryOrder{get;set;} public int menuRowOrder{get;set;} public string menuParent{get;set;}
  double current;
  bool needsReview;
  public bool NeedsReview{get{return needsReview;}set{if(needsReview==value)return;needsReview=value;Notify("NeedsReview");}}
  public double Value{get{return current;}set{if(Math.Abs(current-value)<.00000001)return;current=value;Notify("Value");Notify("DisplayValue");}}
  public string DisplayValue{get{return type==4?((int)Value).ToString("X6"):Value.ToString("0.###",CultureInfo.InvariantCulture);}}
  public string Title{get{string v;return SettingText.Title(this,OptionPresentation.Title(key)??(Titles.TryGetValue(key,out v)?v:label));}}
  public string Description{get{return Titles.ContainsKey(key)&&!string.Equals(label,Title,StringComparison.OrdinalIgnoreCase)?label:"";}}
  public bool Quick{get{return Titles.ContainsKey(key);}}
  public bool hidden{get;set;}
  [ScriptIgnore] public bool VisibleInOptions{get{return !hidden&&OptionPresentation.Visible(key);}}
  [ScriptIgnore] public string Category{get{return menuCategory??OptionPresentation.Category(this);}}
  [ScriptIgnore] public string OptionParent{get{return menuCategory==null?OptionPresentation.Parent(this):menuParent;}}
  [ScriptIgnore] public string DisplayHelp{get{return OptionPresentation.Help(this);}}
  [ScriptIgnore] public bool UsesDropdown{get{return type==3||OptionPresentation.Named(key);}}
  [ScriptIgnore] public int OptionDepth{get;internal set;}
  [ScriptIgnore] public string ParentTitle{get;internal set;}
  List<OptionGuide> optionGuides=new List<OptionGuide>();
  [ScriptIgnore] public List<OptionGuide> OptionGuides{get{return optionGuides;}internal set{optionGuides=value;Notify("OptionGuides");}}
  public List<Choice> Options(){
   var named=OptionPresentation.Choices(key);if(named!=null)return named;
   var parts=(choices??"").Split(new[]{' '},StringSplitOptions.RemoveEmptyEntries);
   // Legacy integer choices can omit a list; the renderer accepts their
   // bounded min/max/step range. Keep them valid in the full catalogue too.
   if(type==3&&parts.Length==0&&step>0&&(max-min)/step<=256)
    parts=Enumerable.Range(0,(int)Math.Floor((max-min)/step)+1).Select(i=>(min+i*step).ToString(CultureInfo.InvariantCulture)).ToArray();
   var words=label.Contains(":")?label.Substring(label.IndexOf(':')+1).Split('/'):new string[0];
   var result=new List<Choice>();
   for(int i=0;i<parts.Length;i++){double n;if(!double.TryParse(parts[i],NumberStyles.Float,CultureInfo.InvariantCulture,out n))continue;string title=i<words.Length?words[i].Trim():parts[i];
    if(key=="RVK_SunRes"||key=="RVK_PtRes")title=parts[i]+" px";
    if(key=="RVK_UiRate")title=n==0?"Every frame":parts[i]+" fps";
    if(key=="RVK_RenderScale")title=parts[i]+"%";
    if(key=="RVK_Aniso")title=n==1?"Off":parts[i]+"×";
    if(title.Length>65)title=parts[i];result.Add(new Choice{Value=n,Label=title});}
   return result;
  }
  public double Normalize(double v){
   if(double.IsNaN(v)||double.IsInfinity(v))throw new ArgumentException("Enter a finite number.");
   if(v<min-1e-6||v>max+1e-6)throw new ArgumentException("Choose a value between "+min.ToString("0.###")+" and "+max.ToString("0.###")+".");
   v=Math.Max(min,Math.Min(max,v));
   if(type==0)return v==0?0:1;
   if(type==1||type==4)v=Math.Round(v);
   if(type==3&&!Options().Any(o=>Math.Abs(o.Value-v)<.00001))throw new ArgumentException("Choose one of the listed values.");
   return v;
  }
  public string Serialize(double v){v=Normalize(v);return type==4?((int)v).ToString("X6"):v.ToString("0.#########",CultureInfo.InvariantCulture);}
  public double Parse(string v){if(type==4)return int.Parse(v.Trim().Replace("#","").Replace("0x",""),NumberStyles.HexNumber,CultureInfo.InvariantCulture);return double.Parse(v,NumberStyles.Float,CultureInfo.InvariantCulture);}
  public event PropertyChangedEventHandler PropertyChanged;
  void Notify(string name){PropertyChanged?.Invoke(this,new PropertyChangedEventArgs(name));}
  static readonly Dictionary<string,string> Titles=new Dictionary<string,string>{
   {"RVK_VisualStyle","Visual style"},{"RVK_StylePower","Style strength"},
   {"RVK_Enhance","Graphics enhancements"},{"RVK_ReworkSound","Reworked Sound"},{"RVK_InstantTips","Instant tooltips"},{"RVK_ZoneScreen","Zoning screens"},{"RVK_ZoneClick","Click to continue after zoning"},
   {"RVK_PerfCosts","Detailed Performance Costs"},{"RVK_RenderBg","Render while AO is in the background"},{"RVK_SunShadow","Sun shadows"},{"RVK_SunDist","Sun-shadow distance"},
   {"RVK_SunRes","Sun-shadow resolution"},{"RVK_GrassOn","Ground grass"},{"RVK_GrassDist","Grass distance"},
   {"RVK_GrassFar","Distant grass"},{"RVK_GrassBlades","Grass density"},{"RVK_WaterOn","Enhanced water"},{"RVK_WaterQual","Water quality"},
   {"RVK_ModernTex","World textures"},{"RVK_EnhancedRocks","Enhanced rocks"},{"RVK_Hdr","HDR lighting"},
   {"RVK_AutoMat","Character & equipment materials"},{"RVK_CharacterStyle","Character & equipment artwork"},
   {"RVK_VividTone","Vivid Tone (optional colour enhancement)"},
   {"RVK_Exposure","Exposure"},{"RVK_Bloom","Bloom"},{"RVK_Sharpen","Sharpening"},{"RVK_Taa","Anti-aliasing"},
   {"RVK_RenderScale","Render resolution"},{"RVK_FrameGen","Frame generation"},{"RVK_AmbientMotes","Ambient life density"},
   {"RVK_FarScenery","Distant scenery"},{"RVK_ImmersiveShips","Immersive ships"},{"RVK_DayCycle","Day and night cycle"}
  };
 }
}

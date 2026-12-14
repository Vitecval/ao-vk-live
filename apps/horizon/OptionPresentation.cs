using System.Collections.Generic;
using System.Linq;

namespace Horizon {
 public static class OptionPresentation {
  static readonly HashSet<string> hidden=new HashSet<string>{
   "RVK_ImprovedTiles","RVK_GroundOn","RVK_GroundOne","RVK_GroundAo","RVK_GroundSun",
   "RVK_SandRipple","RVK_SandPrints","RVK_RippleDepth","RVK_RippleSoft","RVK_DuneLight","RVK_SandGlint",
   "RVK_GroundBlend","RVK_GroundRange","RVK_GroundFar"
  };
  static readonly Dictionary<string,string> shared=new Dictionary<string,string>{
   {"RVK_TerraRough","Surface roughness"},{"RVK_HDGround","HD ground textures"},{"RVK_CliffJoin","Cliff edge softness"},
   {"RVK_GroundRocks","Rocks and scree"},{"RVK_Pebbles","Pebbles"},{"RVK_GroundGrain","Surface grain"},
   {"RVK_SnowPowder","Snow powder"},{"RVK_SnowPrints","Snow footprints"},{"RVK_CliffTex","Cliff texture projection"},
   {"RVK_GroundTess","Snow terrain smoothing"},{"RVK_CliffDepth","Snow cliff relief"},
   {"RVK_CliffRock","Cliff rock detail"},{"RVK_TileHide","Reduce tile repetition"},{"RVK_GroundVary","Terrain colour variation"},
   {"RVK_TerrainFar","Distant terrain detail"}
  };
  static Choice[] Names(int first,params string[] names){return names.Select((name,index)=>new Choice{Value=first+index,Label=name}).ToArray();}
  static readonly Dictionary<string,Choice[]> named=new Dictionary<string,Choice[]>{
   {"RVK_VisualStyle",Names(0,"Horizon","Cyberpunk","Copper Sky")},
   {"RVK_UiStyle",Names(0,"Stock","Cyberpunk")},
   {"RVK_Aniso",new[]{new Choice{Value=1,Label="Off"},new Choice{Value=2,Label="Basic clarity"},new Choice{Value=4,Label="Clear"},new Choice{Value=8,Label="Sharper"},new Choice{Value=16,Label="Sharpest"}}},
   {"RVK_DayCycle",new[]{new Choice{Value=0,Label="Original"},new Choice{Value=2,Label="Enhanced Daylight (happier)"}}},
   {"RVK_TerraBlend",Names(0,"Original","Shared Ground","SharedGround+")},
   {"RVK_WaterQual",Names(1,"Low","Medium","High")},{"RVK_SmokeQual",Names(1,"Low","Medium","High")},
   {"RVK_CloudQual",Names(0,"Low","Medium","High","Ultra")},
   {"RVK_SkyStyle",Names(0,"Current / custom sky","Soft skies and starry nights")},
   {"RVK_Stars",Names(0,"Game stars","Horizon stars")},
   {"RVK_AmbientMode",Names(0,"Off","Automatic (area and time)","Fireflies","Dust","Spores","Spirit motes","Snow crystals","Embers","Ash")},
   {"RVK_Upscaler",Names(0,"Built-in TAA","AMD FSR 2.2","AMD FSR 3.1")},
   {"RVK_WindowDepth",Names(0,"Off","Medium (subtle)","Maximum (strong)")}
  };
  public static bool Visible(string key){return !hidden.Contains(key);}
  public static bool Named(string key){return named.ContainsKey(key);}
  public static List<Choice> Choices(string key){Choice[] values;return named.TryGetValue(key,out values)?values.Select(c=>new Choice{Value=c.Value,Label=c.Label}).ToList():null;}
  public static string Category(Setting setting){return setting.key=="RVK_DayCycle"||setting.key=="RVK_InstantTime"?"Sunlight":shared.ContainsKey(setting.key)||setting.key=="RVK_TerraBlend"?"Terrain":setting.section;}
  public static string Parent(Setting setting){return shared.ContainsKey(setting.key)?setting.key=="RVK_CliffRock"?"RVK_CliffTex":"RVK_TerraBlend":setting.parent;}
  public static string Title(string key){
   string name;
   if(shared.TryGetValue(key,out name))return "SharedGround+ "+name;
   switch(key){
    case "RVK_DayCycle":return "Sunlight";
    case "RVK_TerraBlend":return "Terrain rendering";
    case "RVK_ViewRange":return "View distance";
    case "RVK_DetailRange":return "Rock and shrub distance";
    default:return null;
   }
  }
  public static string Help(Setting setting){
   if(setting.key=="RVK_DayCycle")return "Original sunlight or the brighter Enhanced Daylight look. The normal day and night clock continues; existing custom clock preferences are retained.";
   if(setting.key=="RVK_TerraBlend")return "Choose Original, Shared Ground or SharedGround+. Shared terrain uses AnarchyHD world textures. Choosing a mode replaces the legacy Enhanced Ground override; other terrain preferences are kept.";
   if(setting.key=="RVK_Pebbles")return "Small stones on dirt, gravel and sand with SharedGround+. 0 turns them off; 1 keeps the standard sparse appearance; 2 doubles it.";
   if(setting.key=="RVK_GroundRocks")return "Amount of rocks and scree near cliffs and rough slopes with SharedGround+. 0 turns them off.";
   if(setting.key=="RVK_GroundGrain")return "Fine surface grit near the camera with SharedGround+. 0 turns it off.";
   if(setting.key=="RVK_GroundTess"||setting.key=="RVK_CliffDepth")return "Native snow terrain detail used by SharedGround+ in Penumbra. Original ground boundaries elsewhere are retained.";
   string name;if(shared.TryGetValue(setting.key,out name))return name+" when using SharedGround+ terrain.";
   return setting.help;
  }
 }
}

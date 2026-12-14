using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Windows;
using System.Windows.Media;

namespace Horizon {
 public static class SettingGuidance {
  static Choice C(double value,string label){return new Choice{Value=value,Label=label};}
  static readonly Dictionary<string,Choice[]> levels=new Dictionary<string,Choice[]>{
   {"RVK_StylePower",new[]{C(0,"No style boost · 0%"),C(.25,"Subtle style · 25%"),C(.5,"Half strength · 50%"),C(.75,"Strong style · 75%"),C(1,"Full style · 100%")}},
   {"RVK_Darkness",new[]{C(0,"Bright nights"),C(.5,"Soft darkness"),C(1,"Dark nights"),C(2,"Very dark nights")}},
   {"RVK_PtLight",new[]{C(.25,"Natural"),C(.5,"Brighter"),C(1,"Strong"),C(2,"Very strong")}},
   {"RVK_CharLight",new[]{C(.1,"Subtle"),C(.25,"Natural"),C(.5,"Brighter"),C(1,"Strong"),C(2,"Very strong")}},
   {"RVK_Bloom",new[]{C(.25,"Subtle glow"),C(.5,"Soft glow"),C(1,"Balanced glow"),C(2,"Strong glow"),C(5,"Intense glow")}},
   {"RVK_Exposure",new[]{C(.5,"Dimmer"),C(.75,"Slightly dimmer"),C(1,"Balanced"),C(1.25,"Brighter"),C(1.5,"Very bright"),C(2,"Maximum brightness")}},
   {"RVK_Contrast",new[]{C(.5,"Very soft"),C(.75,"Soft"),C(1,"Balanced"),C(1.25,"Punchy"),C(1.5,"Strong")}},
   {"RVK_Saturation",new[]{C(0,"Black and white"),C(.5,"Muted colours"),C(1,"Natural colours"),C(1.25,"Vibrant colours"),C(1.5,"Strong colours")}},
   {"RVK_GrassBlades",new[]{C(4,"Sparse grass"),C(8,"Light grass"),C(12,"Full grass"),C(20,"Dense grass")}},
   {"RVK_AmbientMotes",new[]{C(0,"None"),C(.5,"Sparse"),C(1,"Subtle"),C(1.5,"Lively"),C(2,"Busy")}},
   {"RVK_LeafDensity",new[]{C(.5,"Light foliage"),C(1,"Natural foliage"),C(1.5,"Full foliage"),C(2,"Dense foliage")}}
  };
  static readonly Dictionary<string,string> descriptions=new Dictionary<string,string>{
   {"RVK_ViewRange","Scales how far you can see. At 1×, AO uses its original view distance."},
   {"RVK_DetailRange","Scales how far away AO shows rocks and shrubs. Higher values can cost performance."},
   {"RVK_SceneryDist","Extends scenery within loaded areas. Buildings and trees reach up to 3×, and rocks and shrubs up to 2×."},
   {"RVK_VisualStyle","Horizon keeps Rubi-Ka’s natural mood. Cyberpunk adds neon and stronger city lighting. Copper Sky brings warm mineral daylight, copper dusk and cool blue shadows."},
   {"RVK_StylePower","How strongly the selected world style changes the lighting, colours and reflections."},
   {"RVK_Darkness","How much detail remains visible at night and in dim interiors. Brighter settings are easier to see; darker settings feel moodier."},
   {"RVK_PixelLight","Gives walls, armour and scenery more depth as lights move across their surfaces."},
   {"RVK_PtLight","How much nearby lamps and fires illuminate the world around them. Natural keeps the usual RKH balance."},
   {"RVK_CharLight","How strongly lights illuminate characters and their equipment. Raise it if people look too dark."},
   {"RVK_Bloom","The soft halo around bright lamps, signs and effects. More glow creates a dreamier look."},
   {"RVK_Exposure","Overall scene brightness. Raise it to reveal dark areas; lower it to keep highlights under control."},
   {"RVK_Contrast","The difference between light and dark. Softer looks gentler; stronger looks more dramatic."},
   {"RVK_Saturation","How colourful the world looks, from muted tones to vivid colours."},
   {"RVK_SsrOn","Lets suitable surfaces reflect nearby scenery and lights. Most noticeable on wet ground and water."},
   {"RVK_Ssr","How visible reflections are on reflective surfaces. Higher values can make the scene feel wetter."},
   {"RVK_SsrGloss","How polished reflective surfaces look. Lower values keep them more matte."},
   {"RVK_SsrWet","How strongly rain and wet surfaces reflect the surroundings."},
   {"RVK_AoOn","Adds soft shading where objects meet, making corners, feet and small details feel grounded."},
   {"RVK_GiOn","Adds a little bounced light so shaded surfaces do not look completely flat."},
   {"RVK_VolOn","Makes light visible in the air, such as beams beneath streetlights and sunlight through haze."},
   {"RVK_FarHaze","Softens distant scenery and helps each area feel more atmospheric."},
   {"RVK_HazeStart","How close to you the distance haze begins. Nearby ground stays clear."},
   {"RVK_HazeEnd","How far away scenery becomes fully softened by haze."},
   {"RVK_GrassBlades","How much grass covers suitable ground. Denser grass looks fuller and can cost performance."},
   {"RVK_AmbientMotes","How many fireflies, spores and similar ambient details appear. Dust is kept lighter automatically."},
   {"RVK_LeafDensity","How full trees and shrubs look. More foliage can cost performance in wooded areas."},
   {"RVK_WaterWaves","How tall waves rise above the water surface. Lower values make calmer water."},
   {"RVK_WaterSheen","The broad shine across the water. Lower values give a softer, less glossy surface."},
   {"RVK_WaterClear","How clearly you can see through the water to characters and scenery below."},
   {"RVK_TreeFade","Blends between distant and detailed trees as you move, reducing sudden changes."},
   {"RVK_UiRate","How often the interface redraws. Higher values feel smoother; lower values can save some rendering work."},
   {"RVK_NormalMaps","Small surface details catch the light, making materials look less flat."},
   {"RVK_CloudsOn","Adds clouds with depth, soft lighting and movement across the sky."},
   {"RVK_Dof","Softens parts of the scene outside the focus area, like a camera lens."},
   {"RVK_MBlurOn","Adds blur during movement. Turn it off if you prefer a sharper view."}
   ,{"RVK_TessOn","Smooths angular surfaces so supported models look rounder. Can cost performance."}
   ,{"RVK_Tess","How strongly supported model surfaces are rounded and smoothed."}
   ,{"RVK_Aniso","Keeps ground and wall textures clearer when viewed at an angle, especially farther away."}
   ,{"RVK_LightGlowOn","Adds a soft glow around visible lamps and other light sources."}
   ,{"RVK_LightGlow","How prominent the glow around lights looks. A subtle setting keeps the image cleaner."}
   ,{"RVK_AreaLightOn","Adds soft fill light and colour bounced from nearby ground, helping shaded areas feel less flat."}
   ,{"RVK_AreaLight","How much soft, bounced light fills shaded surfaces. Lower values preserve deeper shadows."}
  };
  public static List<Choice> Levels(Setting s){Choice[] values;if(!levels.TryGetValue(s.key,out values))return null;return values.Where(x=>x.Value>=s.min-1e-6&&x.Value<=s.max+1e-6).Select(x=>C(x.Value,x.Label+(Math.Abs(x.Value-s.defaultValue)<1e-6?" · default":""))).ToList();}
  public static string Description(Setting s){string value;if(descriptions.TryGetValue(s.key,out value))return value;value=SettingText.Summary(s);if(value.Length>0)return value;
   value=s.DisplayHelp??"";if(value.Length>0&&value.Length<180&&!value.Contains("ao-vk")&&!value.Contains("RVK_"))return value;
   int colon=(s.label??"").IndexOf(':');if(colon>=0){value=s.label.Substring(colon+1).Trim();int bracket=value.IndexOf(" (");if(bracket>=0)value=value.Substring(0,bracket);if(value.Length>25&&value.Length<200&&!value.Contains(" / ")&&!value.Contains("RVK_")){value=value.Replace("ao-vk","RKH");return char.ToUpperInvariant(value[0])+value.Substring(1)+(value.EndsWith(".")?"":".");}}
   string title=s.Title.ToLowerInvariant();var ends=Ends(s);
   string context=string.IsNullOrEmpty(s.ParentTitle)?s.Category.ToLowerInvariant():s.ParentTitle.ToLowerInvariant();
   if(!string.IsNullOrEmpty(s.ParentTitle)){
    if(title.Contains("bright"))return "How bright "+context+" looks. Brighter settings make it more noticeable.";
    if(title.Contains("strength"))return "How strongly "+context+" changes the scene. Start with the default for a balanced result.";
    if(title.Contains("quality"))return "The detail of "+context+". Higher quality can cost performance.";
    if(title.Contains("distance")||title.Contains("range"))return "How far away "+context+" stays visible. A longer distance can cost performance.";
    if(title.Contains("density")||title.Contains("amount"))return "How much "+context+" appears. Higher values make it fuller and busier.";
    if(title.Contains("speed"))return "How quickly "+context+" moves or changes.";
    if(title.Contains("size")||title.Contains("height"))return "The visible size of "+context+". Larger values make it stand out more.";
   }
   if(s.type==0)return "Enables "+title+" in the "+context+" effects. You can switch it back off at any time.";
   if(s.UsesDropdown)return "Choose how "+title+" looks or behaves. Your other settings stay as they are.";
   if(ends.Item1!="Less")return "Adjust "+title+" from "+ends.Item1.ToLowerInvariant()+" to "+ends.Item2.ToLowerInvariant()+". Reset restores the RKH default.";
   return "Adjust the amount of "+title+". The default is a useful starting point; fine tuning keeps your exact value.";
  }
  public static Tuple<string,string> Ends(Setting s){string t=s.Title.ToLowerInvariant();
   if(t.Contains("darkness"))return Tuple.Create("Brighter","Darker");
   if(t.Contains("bright")||t.Contains("exposure"))return Tuple.Create("Dimmer","Brighter");
   if(t.Contains("distance")||t.Contains("range"))return Tuple.Create("Nearer","Farther");
   if(t.Contains("density")||t.Contains("amount"))return Tuple.Create("Sparse","Dense");
   if(t.Contains("speed"))return Tuple.Create("Slower","Faster");
   if(t.Contains("rough"))return Tuple.Create("Smooth","Rough");
   if(t.Contains("size")||t.Contains("height"))return Tuple.Create("Smaller","Larger");
   if(t.Contains("gloss")||t.Contains("reflect"))return Tuple.Create("Matte","Reflective");
   if(t.Contains("strength")||t.Contains("glow")||t.Contains("contrast"))return Tuple.Create("Subtle","Strong");
   if(t.Contains("duration")||t.Contains("length"))return Tuple.Create("Shorter","Longer");
   return Tuple.Create("Less","More");
  }
  static readonly HashSet<string> multipliers=new HashSet<string>{
   "RVK_DetailRange","RVK_ViewRange","RVK_SceneryDist","RVK_WaterWaves",
   "RVK_DepthSteps","RVK_NormalStr","RVK_GrassBright","RVK_LeafSize","RVK_LeafDensity",
   "RVK_SmokeThick","RVK_SmokeLife","RVK_SkyBright","RVK_StarBright","RVK_Galaxy","RVK_Meteors",
   "RVK_Aurora","RVK_Rainbow","RVK_CloudMorph","RVK_CloudNight","RVK_CloudLow","RVK_CloudSheet",
   "RVK_HeatFlash","RVK_WindStorm","RVK_StormDebris","RVK_StormBolt","RVK_RainWet",
   "RVK_StormDark","RVK_RainVeils","RVK_RainFog","RVK_Lightning","RVK_SandHaze","RVK_SandBlow",
   "RVK_DarkFloor","RVK_TimeSpeed"
  };
  static readonly HashSet<string> distances=new HashSet<string>{
   "RVK_GrassDist","RVK_GrassHeight","RVK_LeafDist","RVK_FolDither","RVK_FoliageLod","RVK_SunDist",
   "RVK_HazeStart","RVK_HazeEnd","RVK_FogRange","RVK_FogClear","RVK_DofFocus","RVK_TessDist",
   "RVK_AoRadius","RVK_GiRadius","RVK_MBlurNear","RVK_PartAbsSize","RVK_PartScale"
  };
  static bool IsFraction(Setting s){return s.min==0&&Math.Abs(s.max-1)<.00001;}
  static string Unit(Setting s){
   if(multipliers.Contains(s.key))return "×";
   if(distances.Contains(s.key))return " m";
   if(s.key=="RVK_WakeSpeed")return " m/s";
   return s.key=="RVK_RenderScale"||IsFraction(s)?"%":"";
  }
  static string Formatted(Setting s,double value,string format){
   string unit=Unit(s);
   if(unit=="%"&&IsFraction(s))value*=100;
   return value.ToString(format,CultureInfo.InvariantCulture)+unit;
  }
  public static string Value(Setting s){return s.type==4?"#"+s.DisplayValue:Formatted(s,s.Value,"0.##");}
  public static string ExactText(Setting s){return ExactText(s,s.Value);}
  public static string ExactText(Setting s,double value){return s.type==4?((int)value).ToString("X6",CultureInfo.InvariantCulture):Formatted(s,value,"0.#########");}
  public static double ParseExact(Setting s,string text){
   text=text.Trim();
   if(s.type==4)return s.Parse(text);
   string unit=Unit(s).Trim();
   if(unit=="×"&&text.EndsWith("x",StringComparison.OrdinalIgnoreCase))return s.Parse(text.Substring(0,text.Length-1));
   if(unit.Length==0||!text.EndsWith(unit,StringComparison.OrdinalIgnoreCase))return s.Parse(text);
   double value=s.Parse(text.Substring(0,text.Length-unit.Length));
   return unit=="%"&&IsFraction(s)?value/100:value;
  }
 }

 // Small teaching diagrams, never presented as actual AO screenshots.
 public sealed class SettingIllustration:FrameworkElement {
  readonly Setting setting;public SettingIllustration(Setting value){setting=value;Width=72;Height=52;IsHitTestVisible=false;ToolTip="Illustration of this effect";}
  protected override void OnRender(DrawingContext d){
   var line=new Pen(new SolidColorBrush(Color.FromRgb(83,117,132)),1);var ground=new SolidColorBrush(Color.FromRgb(38,59,70));
   d.DrawRoundedRectangle(new SolidColorBrush(Color.FromRgb(15,28,36)),line,new Rect(0,0,72,52),5,5);
   d.DrawRectangle(ground,null,new Rect(1,36,70,15));
   bool character=setting.key=="RVK_CharLight",lamp=setting.key=="RVK_PtLight",night=setting.key=="RVK_Darkness";
   var light=new SolidColorBrush(Color.FromRgb(166,207,219));
   if(lamp){d.DrawLine(new Pen(light,2),new Point(30,38),new Point(30,12));d.DrawLine(new Pen(light,2),new Point(30,12),new Point(46,12));d.DrawEllipse(new SolidColorBrush(Color.FromArgb(90,223,203,142)),null,new Point(46,39),21,6);d.DrawLine(new Pen(new SolidColorBrush(Color.FromArgb(60,223,203,142)),12),new Point(46,17),new Point(46,35));d.DrawEllipse(Brushes.Wheat,null,new Point(46,14),4,2);}
   else if(character){d.DrawEllipse(light,null,new Point(36,17),5,5);d.DrawRoundedRectangle(light,null,new Rect(29,24,14,15),3,3);d.DrawLine(new Pen(light,3),new Point(32,36),new Point(30,45));d.DrawLine(new Pen(light,3),new Point(40,36),new Point(42,45));d.DrawEllipse(new SolidColorBrush(Color.FromArgb(30,255,223,171)),null,new Point(36,23),23,20);}
   else if(night){d.DrawEllipse(new SolidColorBrush(Color.FromRgb(188,212,225)),null,new Point(52,14),7,7);d.DrawEllipse(new SolidColorBrush(Color.FromRgb(15,28,36)),null,new Point(55,11),7,7);foreach(var p in new[]{new Point(13,12),new Point(29,8),new Point(21,24)})d.DrawEllipse(light,null,p,1,1);}
   else{d.DrawRectangle(new LinearGradientBrush(Color.FromRgb(150,180,190),Color.FromRgb(45,74,91),0),line,new Rect(20,19,24,19));d.DrawLine(new Pen(light,1),new Point(48,9),new Point(62,9));d.DrawLine(new Pen(light,1),new Point(55,2),new Point(55,16));d.DrawEllipse(Brushes.Wheat,null,new Point(55,9),3,3);d.DrawEllipse(new SolidColorBrush(Color.FromArgb(40,128,204,222)),null,new Point(46,39),19,5);}
  }
 }
}

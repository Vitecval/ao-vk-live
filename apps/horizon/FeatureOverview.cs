using System.Collections.Generic;
using System;
using System.Globalization;
using System.Web.Script.Serialization;
namespace Horizon {
 public sealed class FeatureGroup {public string Title{get;set;}public string Body{get;set;}}
 public static class FeatureOverview {
  public static string ArtworkSummary(){try{var data=new JavaScriptSerializer{MaxJsonLength=32000000}.Deserialize<Dictionary<string,object>>(App.ResourceText("full-manifest.json"));var coverage=(Dictionary<string,object>)data["artworkCoverage"];return Convert.ToInt32(coverage["hdReplacementIds"]).ToString("N0",CultureInfo.InvariantCulture)+" enhanced textures · "+Convert.ToDouble(coverage["surfaceCoveragePercent"]).ToString("0",CultureInfo.InvariantCulture)+"% of the Full HD surface library";}catch{return "Enhanced world, character and equipment artwork with Full HD";}}
  static FeatureGroup Group(string title,params string[] items){return new FeatureGroup{Title=title,Body="• "+string.Join("\n• ",items)};}
  public static List<FeatureGroup> All(bool interfaceStyles=false){return new List<FeatureGroup>{
   Group("Light & atmosphere","Sunlight and subtle moonlit nights","Shadows from the sun, moon and local lights","Working streetlights, signs, fires and interior lamps","Light beams, soft glow and restrained bloom","Gentler lighting around entrances","Deeper corners and softer reflected light"),
   Group("Skies & weather","Soft daytime skies, sunsets and starry nights","A visible moon, shooting stars and auroras","Rain, storms, lightning and blowing sand","Playfield-aware haze, mist and drifting fog","Different atmospheres for areas such as Penumbra and Inferno","Cloud movement and cloud shadows"),
   Group("Landscape & rocks","SharedGround+ terrain detail","More dimensional rocks and cliffs","Less repetitive rock and terrain patterns","Pebbles, scree and fine ground detail","Snow cover and fading snow footprints","Enhanced terrain and matching distant detail"),
   Group("Trees & plants","Fuller tree foliage and enhanced trunks","Improved distant trees with smoother transitions","Grass, wildflowers and distant grass","Wind movement in plants and leaves","Grass reacting to nearby characters","Falling leaves and grass trails"),
   Group("Water","Moving waves and improved water surfaces","Reflections and underwater visibility","Swimming wakes, ripples and splashes","Foam, spray and churning water","Caustics and shoreline detail","Water quality and appearance controls"),
   Group("A world with more life","Area-appropriate fireflies, dust, spores and motes","Changing apartment windows","More varied ships and aerial traffic","Aircraft navigation lights","Occasional birds, moths and shoreline movement","Moving banners, electrical activity and distant events"),
   Group("Surfaces & HD artwork","Enhanced world, building and ground textures in Full HD","Character, armour and equipment artwork options","Surface depth, roughness and material detail","Original-style HD pavement and tiles","Wet surfaces, puddles and reflections","Original artwork remains an option"),
   Group("Effects","Upgraded combat and environmental particles","Particle trails, lighting and motion","Simulated smoke and drifting wisps","Bloom and luminous signs","Optional colour grading and Vivid Tone","Optional depth of field and motion blur"),
   Group("Your preferred look","Horizon, Cyberpunk and Copper Sky world styles","Adjustable style strength","Save and edit your own lighting looks","Original, Low, Medium, High and Ultra quality presets","Named personal graphics presets",interfaceStyles?"Independent Stock or Cyberpunk interface artwork":"Set graphics options individually"),
   Group("Clarity & performance","Anti-aliasing and sharpening","Render resolution and AMD upscaling options","Optional frame generation on supported systems","Prepared materials and reusable shader caches","Distant scenery and detail controls","Background rendering and frame-rate controls"),
   Group("Everyday improvements","Instant tooltips","Optional zoning screens and click to continue","Live graphics changes in game or in this app","Searchable, categorized graphics settings","Improved alien-mission maps","Window, resolution and graphics-card choices","Keyboard shortcuts and an optional performance display"),
   Group("Installation & updates","Lite keeps most original textures; Full HD adds texture packs","Resumable downloads and repair tools","Updates preserve personal settings and downloaded artwork","Support for local previews that can update later","Optional memory support for the classic client","Private issue reports and player suggestions")
  };}
 }
}

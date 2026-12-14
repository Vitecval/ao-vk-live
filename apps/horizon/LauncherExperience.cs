using System;
using System.Collections.Generic;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
namespace Horizon {
 public static class SettingText {
  static readonly Dictionary<string,string> names=new Dictionary<string,string>{
   {"RVK_Enhance","Graphics enhancements"},{"RVK_UiRate","Interface refresh rate"},{"RVK_RenderScale","Render resolution"},{"RVK_FrameGen","Frame generation"},{"RVK_PixelLight","Detailed lighting"},{"RVK_Particles","Enhanced particles"},{"RVK_SkipHugeShadows","Limit very large shadows"},{"RVK_ProcSky","Dynamic sky"},{"RVK_SkyZone","Playfield sky colours"},{"RVK_SkyBright","Sky brightness"},{"RVK_Darkness","Night and interior darkness"},{"RVK_WeatherOn","Enhanced weather"},{"RVK_WeatherAmt","Weather intensity"},{"RVK_FogMode","Fog style"},{"RVK_WaterOn","Enhanced water"},{"RVK_WorldLife","World activity"},{"RVK_AmbientMode","Ambient life"},{"RVK_DayCycle","Sunlight"},{"RVK_InstantTime","Time of day override"},{"RVK_GiOn","Reflected light"},{"RVK_AoOn","Contact shading"},{"RVK_SsrOn","Surface reflections"},{"RVK_VolOn","Light beams and atmosphere"},{"RVK_ModernTex","Enhanced world textures"},{"RVK_EnhancedRocks","3D rocks and cliffs"},{"RVK_TerraBlend","Ground appearance"},{"RVK_AutoMat","Character and equipment materials"},{"RVK_CharacterStyle","Character artwork"},{"RVK_NormalMaps","Detailed surface lighting"},{"RVK_BumpOn","Surface depth"},{"RVK_Hdr","High-range lighting"},{"RVK_LightGlowOn","Light glow"},{"RVK_AreaLightOn","Lamps and lit surfaces"},{"RVK_VividTone","Vivid colours"},{"RVK_GradeOn","Colour adjustments"},{"RVK_SunRes","Shadow detail"},{"RVK_SunCascade","Shadow distance layers"},{"RVK_PtRes","Local shadow detail"},{"RVK_GrassBlades","Grass density"},{"RVK_LeafOn","Enhanced leaves"},{"RVK_TreeVolume","Fuller tree foliage"},{"RVK_TreeFar","Enhanced distant trees"},{"RVK_CloudsOn","Volumetric clouds"},{"RVK_FarHaze","Distance haze"},{"RVK_Taa","Smooth edges"},{"RVK_Dof","Camera focus blur"},{"RVK_MBlurOn","Motion blur"},{"RVK_PerfHud","Performance display"}
  };
  static readonly Dictionary<string,string> summaries=new Dictionary<string,string>{
   {"RVK_Enhance","The main switch for RKH's visual enhancements."},{"RVK_InstantTips","Show item information without the usual hover delay."},{"RVK_WaterOn","Waves, reflections, swimming wakes and clearer underwater detail."},{"RVK_GrassOn","Adds grass and wildflowers to suitable ground."},{"RVK_EnhancedRocks","Adds shape and depth to cliffs and rocks. Can cost performance in rocky areas."},{"RVK_SunShadow","Adds shadows that follow the sun and moon."},{"RVK_Taa","Reduces jagged edges and shimmering while you move."},{"RVK_RenderScale","100% is native resolution. Lower is faster; higher adds detail."},{"RVK_FrameGen","Adds intermediate frames on supported systems. May increase input delay."},{"RVK_AmbientMode","Small details such as fireflies, dust and spores, matched to the area."},{"RVK_WorldLife","Adds subtle activity to cities, lamps, traffic and the surrounding world."},{"RVK_TerraBlend","Choose the original ground or enhanced SharedGround+ terrain."},{"RVK_Hdr","Keeps bright lights and dark areas looking more natural."},{"RVK_ModernTex","Uses your installed Full HD world artwork."},{"RVK_Darkness","Choose how dark nights, storms and interiors feel."}
  };
  public static string Title(Setting s,string fallback){string name;if(names.TryGetValue(s.key,out name))return name;string text=fallback??s.label;
   int colon=text.IndexOf(':');if(colon>0&&colon<48){string prefix=text.Substring(0,colon);text=prefix=="Sky"||prefix=="Smoke"||prefix=="Weather"||prefix=="Vivid Tone"?text.Substring(colon+1).Trim():prefix;}
   int bracket=text.IndexOf(" (");if(bracket>0)text=text.Substring(0,bracket);if(text.Length>0)text=char.ToUpperInvariant(text[0])+text.Substring(1);return text;
  }
  public static string Summary(Setting s){string text;return summaries.TryGetValue(s.key,out text)?text:"";}
 }
 public partial class MainWindow {
  StyleProfiles looks;bool syncingExperience,focusSettings;string activeLook;string currentPage="Graphics";bool updateAvailable;
  void InitializeExperience(){
   if(!App.RenderingPreview){Width=Math.Min(1280,SystemParameters.WorkArea.Width-32);Height=Math.Min(880,SystemParameters.WorkArea.Height-32);}
   FeatureCards.ItemsSource=FeatureOverview.All(catalog.settings.Any(x=>x.key=="RVK_UiStyle"));
   ArtworkSummary.Text=FeatureOverview.ArtworkSummary();
   SectionFilter.Items.Add("Look & atmosphere");
   try{looks=new StyleProfiles(App.StateRoot);}catch(Exception ex){App.Trace(ex.Message);}
   RefreshLookPicker();UiStylePicker.ItemsSource=new[]{"Original AO","Modern / Cyberpunk"};RefreshExperience();
  }
  void RefreshLookPicker(){syncingExperience=true;try{StylePicker.ItemsSource=OptionPresentation.Choices("RVK_VisualStyle").Cast<object>().Concat(looks==null?Enumerable.Empty<object>():looks.Looks.Cast<object>()).ToList();}finally{syncingExperience=false;}}
  void RefreshExperience(){if(StylePicker==null||UiStylePicker==null||catalog==null)return;syncingExperience=true;try{
   var style=catalog.settings.First(x=>x.key=="RVK_VisualStyle");
   var ui=catalog.settings.FirstOrDefault(x=>x.key=="RVK_UiStyle");
   UiStyleCard.Visibility=ui==null?Visibility.Collapsed:Visibility.Visible;
   UiStyleColumn.Width=ui==null?new GridLength(0):new GridLength(.8,GridUnitType.Star);
   StylePicker.SelectedItem=activeLook==null
    ? (object)StylePicker.Items.OfType<Choice>().FirstOrDefault(x=>x.Value==style.Value)
    : StylePicker.Items.OfType<SavedLook>().FirstOrDefault(x=>x.Name==activeLook);
   UiStylePicker.SelectedIndex=ui==null?-1:ui.Value>.5?1:0;
   StylePicker.IsEnabled=store!=null&&!busy;
   UiStylePicker.IsEnabled=ui!=null&&StylePicker.IsEnabled;
   SaveLookButton.IsEnabled=store!=null&&!busy&&looks!=null;
   var saved=looks?.Looks.FirstOrDefault(x=>x.Name==activeLook);bool edited=saved!=null&&saved.Values.Any(p=>{var option=catalog.settings.FirstOrDefault(x=>x.key==p.Key);return option!=null&&StyleProfiles.Includes(option)&&Math.Abs(option.Value-p.Value)>.000001;});
   SaveLookButton.Content=edited?"Save look changes…":"Save look…";
  }finally{syncingExperience=false;}}
  void Style_Changed(object sender,SelectionChangedEventArgs e){if(syncingExperience||store==null||busy||!ready||StylePicker.SelectedItem==null)return;
   try{if(!SavePending())return;activeLook=null;if(StylePicker.SelectedItem is Choice choice){Change(catalog.settings.First(x=>x.key=="RVK_VisualStyle"),choice.Value);SavePending();looks?.Select(client,null);}
    else if(StylePicker.SelectedItem is SavedLook look){var values=looks.Values(look,catalog);store.Save(values);presets?.RecordEdits(client,values);activeLook=look.Name;looks.Select(client,look.Name);RefreshSettings(true);Status(look.Name+" applied.","Quality and interface choices are kept.");}RefreshExperience();
   }catch(Exception ex){Status("Could not apply this look.",ex.Message);RefreshExperience();}
  }
  void UiStyle_Changed(object sender,SelectionChangedEventArgs e){if(!syncingExperience&&ready&&store!=null&&UiStylePicker.SelectedIndex>=0)Change(catalog.settings.First(x=>x.key=="RVK_UiStyle"),UiStylePicker.SelectedIndex);}
  void CustomizeLook_Click(object sender,RoutedEventArgs e){Search.Text="";SectionFilter.SelectedItem="Look & atmosphere";}
  void FocusSettings_Click(object sender,RoutedEventArgs e){focusSettings=!focusSettings;FocusSettingsButton.Content=focusSettings?"Show presets":"Expand settings";Filter();}
  public void PreviewCategory(string category){if(SectionFilter.Items.Contains(category)){ShowPage("Graphics");SectionFilter.SelectedItem=category;}}
  void SaveLook_Click(object sender,RoutedEventArgs e){if(store==null||looks==null||!SavePending())return;string name=AskName("Save your look",activeLook??"My "+(StylePicker.SelectedItem?.ToString()??"Horizon"));if(name==null)return;
   try{looks.Save(name,catalog,activeLook);activeLook=name;looks.Select(client,name);RefreshLookPicker();RefreshExperience();Status("Look saved.","Choose it from World style whenever you like.");}catch(Exception ex){Status("Could not save this look.",ex.Message);}
  }
  string AskName(string title,string initial){
   var dialog=new Window{Title=title,Owner=this,Width=430,Height=210,ResizeMode=ResizeMode.NoResize,WindowStartupLocation=WindowStartupLocation.CenterOwner,Background=(Brush)new BrushConverter().ConvertFromString("#111D23"),Foreground=Brushes.White};
   var panel=new StackPanel{Margin=new Thickness(24)};panel.Children.Add(new TextBlock{Text=title,FontSize=20,Margin=new Thickness(0,0,0,16)});var input=new TextBox{Text=initial,MaxLength=60};panel.Children.Add(input);
   var buttons=new StackPanel{Orientation=Orientation.Horizontal,HorizontalAlignment=HorizontalAlignment.Right,Margin=new Thickness(0,16,0,0)};var cancel=new Button{Content="Cancel",IsCancel=true,Margin=new Thickness(0,0,10,0)};var save=new Button{Content="Save",IsDefault=true,Style=(Style)FindResource("PrimaryButton")};save.Click+=(s,e)=>dialog.DialogResult=true;buttons.Children.Add(cancel);buttons.Children.Add(save);panel.Children.Add(buttons);dialog.Content=panel;dialog.Loaded+=(s,e)=>{input.Focus();input.SelectAll();};return dialog.ShowDialog()==true?input.Text:null;
  }
  void SavePresetDialog_Click(object sender,RoutedEventArgs e){string name=AskName("Save graphics preset",PresetName.Text);if(name!=null){PresetName.Text=name;SavePreset_Click(sender,e);}}
  void RefreshNotice(){if(UpdateNotice==null)return;UpdateNotice.Visibility=updateAvailable&&currentPage=="Graphics"?Visibility.Visible:Visibility.Collapsed;if(nav.ContainsKey("Updates"))nav["Updates"].ToolTip=updateAvailable?"An update is available":"Keep Horizon up to date";}
 }
}

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace Horizon {
 public static class PresetTests {
  static void Check(bool value,string message,List<string> checks){if(!value)throw new Exception(message);checks.Add(message);}
  static Setting Option(string key,double value=0){return new Setting{key=key,label=key,section="Test",type=0,min=0,max=1,defaultValue=value,Value=value};}
  static Catalog Definitions(params Setting[] settings){return new Catalog{settings=settings.ToList(),presets=new List<Preset>{new Preset{name="Balanced",values=new Dictionary<string,double>{{"A",1}}}}};}
  public static void Run(string root){
   var soundCatalog=Catalog.Load();var sound=soundCatalog.settings.Single(s=>s.key=="RVK_ReworkSound");
   if(sound.type!=0||sound.defaultValue!=0||sound.min!=0||sound.max!=1||sound.Title!="Reworked Sound"||!sound.Quick)throw new Exception("Reworked Sound must be a visible default-off toggle.");
   if(soundCatalog.presets.Any(p=>!p.values.ContainsKey("RVK_ReworkSound")||p.values["RVK_ReworkSound"]!=0))throw new Exception("A shipped preset enables Reworked Sound without an explicit choice.");
   var checks=new List<string>();
   foreach(string key in new[]{"RVK_StylePower","RVK_Darkness","RVK_PtLight","RVK_CharLight","RVK_Bloom"}){
    var option=soundCatalog.settings.Single(s=>s.key==key);var levels=SettingGuidance.Levels(option);
    Check(levels.Count>2&&levels.All(c=>option.Normalize(c.Value)>=option.min)&&levels.Count(c=>c.Label.EndsWith(" · default"))==1,"Named levels stay valid and identify the real default: "+key,checks);
   }
   var precise=soundCatalog.settings.Single(s=>s.key=="RVK_StylePower");precise.Value=.735;
   Check(SettingGuidance.ExactText(precise)=="73.5%"&&Math.Abs(SettingGuidance.ParseExact(precise,SettingGuidance.ExactText(precise))-.735)<1e-9,"Percentage editing retains an exact custom value without rounding it to a named level",checks);
   Check(SettingGuidance.ParseExact(precise,"50%")==.5&&SettingGuidance.ParseExact(precise,"0.5")==.5,"Fine tuning accepts both percentages and existing numeric notation",checks);
   var lookCatalog=Catalog.Load();foreach(var option in lookCatalog.settings)option.Value=option.defaultValue;
   lookCatalog.settings.Single(s=>s.key=="RVK_VisualStyle").Value=1;lookCatalog.settings.Single(s=>s.key=="RVK_Bloom").Value=.7;
   var looks=new StyleProfiles(root);var savedLook=looks.Save("My neon",lookCatalog);
   Check(savedLook.Values["RVK_VisualStyle"]==1&&savedLook.Values["RVK_Bloom"]==.7&&!savedLook.Values.ContainsKey("RVK_RenderScale")&&!savedLook.Values.ContainsKey("RVK_UiStyle")&&!savedLook.Values.ContainsKey("RVK_GrassBlades"),"Saved looks capture lighting preferences without quality, UI or geometry settings",checks);
   looks=new StyleProfiles(root);Check(looks.Values(looks.Looks.Single(),lookCatalog)["RVK_Bloom"]==.7,"Custom lighting look survives reopening",checks);
   looks.Select(root,"My neon");Check(new StyleProfiles(root).Selected(root)=="My neon"&&new StyleProfiles(root).Selected(Path.Combine(root,"Another client"))==null,"Selected custom looks persist per installation without leaking to another client",checks);
   bool reservedLook=false;try{looks.Save("Cyberpunk",lookCatalog);}catch(ArgumentException){reservedLook=true;}Check(reservedLook,"Built-in Horizon and Cyberpunk styles cannot be overwritten",checks);
   lookCatalog.settings.Single(s=>s.key=="RVK_Bloom").Value=.4;looks.Save("My neon",lookCatalog,"My neon");Check(new StyleProfiles(root).Looks.Single().Values["RVK_Bloom"]==.4,"An explicitly edited custom look can be saved again",checks);
   Check(FeatureOverview.All().Count>=12&&FeatureOverview.All().Sum(x=>x.Body.Count(c=>c=='•'))>=70&&FeatureOverview.ArtworkSummary().Contains("14,317"),"About lists the feature families and uses the bundled Full HD coverage count",checks);
   Check(OptionPresentation.Choices("RVK_UiStyle").Select(c=>c.Label).SequenceEqual(new[]{"Stock","Cyberpunk"}),"Interface has separate Stock and Cyberpunk choices",checks);
   var interfaceOptions=soundCatalog.settings.Where(s=>s.section=="Interface").ToArray();
   Check(interfaceOptions.All(s=>s.key=="RVK_UiStyle")&&!soundCatalog.settings.Any(s=>s.key.StartsWith("RVK_Cam"))&&soundCatalog.presets.All(p=>!p.values.ContainsKey("RVK_UiStyle")),"Camera experiments stay out of the catalogue and quality presets retain the interface style",checks);
   var style=soundCatalog.settings.Single(s=>s.key=="RVK_VisualStyle");
   Check(style.type==3&&style.defaultValue==0&&OptionPresentation.Choices(style.key).Select(c=>c.Label).SequenceEqual(new[]{"Horizon","Cyberpunk","Copper Sky"}),"Visual style offers Horizon, Cyberpunk and Copper Sky",checks);
   Check(style.Quick&&!style.hidden&&style.VisibleInOptions,"Visual style is easy to find in the ordinary settings list",checks);
   Check(soundCatalog.settings.Where(s=>s.hidden).All(s=>!s.VisibleInOptions),"The full catalogue never exposes hidden compatibility controls",checks);
   Check(soundCatalog.settings.Single(s=>s.key=="RVK_StylePower").parent==style.key,"Style strength belongs beneath the visual style",checks);
   Check(soundCatalog.presets.All(p=>!p.values.ContainsKey(style.key)&&!p.values.ContainsKey("RVK_StylePower")),"Quality presets retain the independent visual style",checks);
   string initialRoot=Path.Combine(root,"fresh-ultra-selection");Directory.CreateDirectory(initialRoot);var initialStore=new PresetStore(initialRoot);
   initialStore.RememberInitial("C:\\fixture-client",soundCatalog,null);Check(initialStore.Selection("C:\\fixture-client")==null,"Existing clients without the fresh-install marker receive no forced preset",checks);
   initialStore.RememberInitial("C:\\fixture-client",soundCatalog,"Ultra");Check(initialStore.Selection("C:\\fixture-client").BuiltIn=="Ultra","Fresh Ultra is reflected in the preset picker without rewriting settings",checks);
   initialStore.Select("C:\\fixture-client",soundCatalog.presets.First(p=>p.name=="Low"),soundCatalog);initialStore.RememberInitial("C:\\fixture-client",soundCatalog,"Ultra");Check(initialStore.Selection("C:\\fixture-client").BuiltIn=="Low","The fresh-install marker never overrides a later user preset choice",checks);
   foreach(var key in new[]{"RVK_TerrainHD","RVK_BuildingHD"}){
    var material=soundCatalog.settings.Single(s=>s.key==key);
    Check(material.defaultValue==1&&material.Normalize(material.defaultValue)==1,"Fresh catalog enables material loading: "+key,checks);
    Check(soundCatalog.presets.All(p=>!p.values.ContainsKey(key)),"Quality presets preserve the explicit material choice: "+key,checks);
   }
   var old=Definitions(Option("A",1),Option("Personal",1));var current=Definitions(Option("A",1),Option("Personal",1),Option("New",1),Option("Another"));string directory=Path.Combine(root,"named-presets"),client=Path.Combine(root,"client-one"),second=Path.Combine(root,"client-two");Directory.CreateDirectory(directory);
   var store=new PresetStore(directory);var custom=store.SaveNamed(client,"Night play",old);Check(custom.values.Count==2&&custom.values["A"]==1,"Named preset captures the current catalog values",checks);
   var reopened=new PresetStore(directory);Check(reopened.ActiveCustom(client).Name=="Night play"&&reopened.ActiveCustom(second)==null,"Named presets and selected client survive restart without selecting another client",checks);
   Check(reopened.Missing(client,current).SetEquals(new[]{"New","Another"}),"New catalog options remain unreviewed in an old custom preset",checks);
   Check(!reopened.Values(custom,current).ContainsKey("New"),"Applying an old custom preset does not write an unreviewed new default",checks);
   reopened.RecordEdits(client,new Dictionary<string,double>{{"New",0}});Check(reopened.Missing(client,current).SetEquals(new[]{"Another"})&&reopened.ActiveCustom(client).Values["New"]==0,"Explicitly choosing off reviews only that new option",checks);
   reopened=new PresetStore(directory);Check(!reopened.Missing(client,current).Contains("New")&&reopened.Missing(client,current).Contains("Another"),"Review choices persist while the other new option stays pending",checks);
   var copy=reopened.SaveNamed(client,"Night play copy",current);Check(!copy.values.ContainsKey("Another"),"Save as does not silently acknowledge an unreviewed new option",checks);
   string path=Path.Combine(directory,"presets.json"),before=File.ReadAllText(path);try{reopened.SaveNamed(second,"Night play",old);throw new Exception("Duplicate name accepted");}catch(ArgumentException){}Check(File.ReadAllText(path)==before,"Duplicate names cannot replace another preset",checks);
   try{reopened.SaveNamed(client,"Balanced",old);throw new Exception("Built-in name accepted");}catch(ArgumentException){}Check(File.ReadAllText(path)==before,"Custom names cannot replace built-in presets",checks);
   reopened.Select(second,old.presets[0],old);var defaults=reopened.NewBuiltInValues(second,current);Check(defaults.Count==2&&defaults["New"]==1&&defaults["Another"]==0&&!defaults.ContainsKey("Personal"),"Built-in upgrade supplies only new defaults and keeps existing personal choices",checks);
   reopened.AcknowledgeBuiltIn(second,current);Check(new PresetStore(directory).NewBuiltInValues(second,current).Count==0,"Built-in defaults are applied once across restarts",checks);
   var remembered=reopened.ActiveCustom(client).Values["A"];before=File.ReadAllText(path);using(var held=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read)){try{reopened.RecordEdits(client,new Dictionary<string,double>{{"A",0}});throw new Exception("Locked preset file replaced");}catch(IOException){}}
   Check(File.ReadAllText(path)==before&&reopened.ActiveCustom(client).Values["A"]==remembered,"Failed atomic save preserves both on-disk and in-memory preset values",checks);
   Check(File.Exists(path+".backup")&&new JavaScriptSerializer().Deserialize<PresetData>(File.ReadAllText(path+".backup")).Format==1,"Preset replacement keeps a readable previous file",checks);
   string corrupt=Path.Combine(root,"corrupt-presets");Directory.CreateDirectory(corrupt);File.WriteAllText(Path.Combine(corrupt,"presets.json"),"invalid-json");try{new PresetStore(corrupt);throw new Exception("Corrupt presets accepted");}catch(IOException){}Check(File.ReadAllText(Path.Combine(corrupt,"presets.json"))=="invalid-json","Unreadable preset files are preserved instead of overwritten",checks);
   File.WriteAllText(Path.Combine(root,"PRESET-TEST-RESULTS.json"),new JavaScriptSerializer().Serialize(new{result="passed",checks,retailClientsChanged=false}));
  }
  static IEnumerable<DependencyObject> Descendants(DependencyObject root){for(int i=0;i<VisualTreeHelper.GetChildrenCount(root);i++){var child=VisualTreeHelper.GetChild(root,i);yield return child;foreach(var nested in Descendants(child))yield return nested;}}
  static void Capture(MainWindow window,string path){var visual=(FrameworkElement)window.Content;visual.Measure(new Size(window.Width,window.Height));visual.Arrange(new Rect(0,0,window.Width,window.Height));visual.UpdateLayout();var bitmap=new System.Windows.Media.Imaging.RenderTargetBitmap((int)window.Width,(int)window.Height,96,96,PixelFormats.Pbgra32);bitmap.Render(visual);var encoder=new System.Windows.Media.Imaging.PngBitmapEncoder();encoder.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(bitmap));using(var file=File.Create(path))encoder.Save(file);}
  public static async Task TooltipUi(string root){
   var checks=new List<string>();App.RenderingPreview=true;
   string client=Path.Combine(root,"AO tooltip UI fixture");Directory.CreateDirectory(client);
   foreach(var name in new[]{"AnarchyOnline.exe","Anarchy.exe","randy31.dll","ao-vk.dll"})File.WriteAllText(Path.Combine(client,name),"dummy never loaded");
   App.ClientArgument=client;
   var window=new MainWindow{Left=-3000,Top=-3000,ShowActivated=false,ShowInTaskbar=false};
   try{
    window.Show();await Task.Delay(150);window.PreviewPage("Graphics");
    ((System.Windows.Controls.Primitives.Selector)window.FindName("SectionFilter")).SelectedItem="General";
    window.UpdateLayout();await Task.Delay(50);
    var row=Descendants(window).OfType<SettingRow>().Single(r=>(r.DataContext as Setting)?.key=="RVK_InstantTips");
    var toggle=Descendants(row).OfType<CheckBox>().Single();
    Check(toggle.IsChecked==false,"General checkbox starts off",checks);
    Check(Descendants(row).OfType<TextBlock>().Any(t=>t.Text=="Instant tooltips")&&Descendants(row).OfType<TextBlock>().Any(t=>t.Text=="Show item and interface tooltips without the usual hover delay."),"Exact label and help are displayed",checks);
    toggle.IsChecked=true;await Task.Delay(700);
    var store=new SettingsStore(client,Catalog.Load().settings);
    Check(store.Read()["RVK_InstantTips"]=="1","Checking the real control saves enabled",checks);
    Capture(window,Path.Combine(root,"instant-tooltips-on.png"));
    toggle.IsChecked=false;await Task.Delay(700);
    Check(store.Read()["RVK_InstantTips"]=="0","Unchecking the real control saves disabled",checks);
    Capture(window,Path.Combine(root,"instant-tooltips-off.png"));
    File.WriteAllText(Path.Combine(root,"TOOLTIP-UI-RESULTS.json"),new JavaScriptSerializer().Serialize(new{result="passed",checks,retailClientsChanged=false}));
   }finally{window.Close();}
  }
  public static async Task Ui(string root){
   var checks=new List<string>();App.RenderingPreview=true;string client=Path.Combine(root,"AO preset UI fixture");Directory.CreateDirectory(client);foreach(var name in new[]{"AnarchyOnline.exe","Anarchy.exe","randy31.dll","ao-vk.dll"})File.WriteAllText(Path.Combine(client,name),"dummy never loaded");App.ClientArgument=client;
   var catalog=Catalog.Load();foreach(var s in catalog.settings)s.Value=s.defaultValue;var old=new Catalog{settings=catalog.settings.Where(s=>s.key!="RVK_VividTone"&&s.VisibleInOptions).ToList(),presets=catalog.presets};new PresetStore(App.StateRoot).SaveNamed(client,"UI custom",old);
   File.WriteAllText(Path.Combine(client,"randy-vk.ini"),"[Renderer]\r\nRVK_GroundOn=1\r\nRVK_ImprovedTiles=1\r\nRVK_TerraBlend=1.5\r\n");
   var window=new MainWindow{Left=-3000,Top=-3000,ShowActivated=false,ShowInTaskbar=false};try{window.Show();await Task.Delay(150);window.PreviewPage("Graphics");var filter=(ListBox)window.FindName("SectionFilter");
    var settings=(ListBox)window.FindName("SettingsList");var grouped=(System.Windows.Data.ListCollectionView)settings.ItemsSource;
    Check((string)filter.SelectedItem=="All settings"&&settings.Items.Count==catalog.settings.Count(s=>s.VisibleInOptions),"Graphics opens with every available option rather than the common subset",checks);
    Check(settings.Items.Cast<Setting>().All(s=>s.key!="RVK_GroundOn"&&s.key!="RVK_ImprovedTiles"),"Enhanced Ground Renderer and ICC Tiles stay out of the options list",checks);
    Check(((TextBlock)window.FindName("PresetStateText")).Text.StartsWith("1 new option"),"Hidden options do not inflate the new-options review count",checks);
    Check(grouped.Groups.Cast<System.Windows.Data.CollectionViewGroup>().Select(g=>(string)g.Name).OrderBy(x=>x).SequenceEqual(catalog.settings.Where(s=>s.VisibleInOptions).Select(s=>s.Category).Distinct().OrderBy(x=>x)),"All settings are grouped under their actual categories",checks);
    Check(filter.Items.Cast<string>().Where(x=>catalog.settings.Any(s=>s.VisibleInOptions&&s.Category==x)).SequenceEqual(grouped.Groups.Cast<System.Windows.Data.CollectionViewGroup>().Select(g=>(string)g.Name)),"The category sidebar follows the same order as the grouped settings",checks);
    Check(filter.TransformToAncestor(window).Transform(new Point(filter.ActualWidth,0)).X<settings.TransformToAncestor(window).Transform(new Point()).X,"Categories remain visible beside the graphics controls",checks);
    foreach(string category in catalog.settings.Where(s=>s.VisibleInOptions).Select(s=>s.Category).Distinct()){
     filter.SelectedItem=category;
     Check(settings.Items.Count>0&&settings.Items.Cast<Setting>().All(s=>s.Category==category),"Sidebar opens only its category: "+category,checks);
    }
    filter.SelectedItem="All settings";
    var hierarchy=settings.Items.Cast<Setting>().ToList();
    Check(hierarchy.Single(s=>s.key=="RVK_FarScenery").OptionDepth==0&&hierarchy.Single(s=>s.key=="RVK_FullScenery").OptionDepth==1&&hierarchy.Single(s=>s.key=="RVK_SceneryFill").OptionDepth==2,"Parent, child and grandchild options retain distinct indentation levels",checks);
    var skyRows=hierarchy.Where(s=>s.Category=="Sky & sunlight").ToList();int cloudStart=skyRows.FindIndex(s=>s.key=="RVK_CloudsOn"),cloudEnd=skyRows.FindLastIndex(s=>s.OptionParent=="RVK_CloudsOn");
    Check(cloudStart>0&&cloudEnd>cloudStart&&skyRows.Skip(cloudStart+1).Take(cloudEnd-cloudStart).All(s=>s.OptionParent=="RVK_CloudsOn"),"Cloud sub-options appear together immediately after their parent in Sky & sunlight",checks);
    Check(!hierarchy.Any(s=>s.key=="RVK_GroundAo"||s.key=="RVK_GroundSun"||s.key=="RVK_SandRipple")&&hierarchy.Single(s=>s.key=="RVK_Pebbles").OptionParent=="RVK_TerraBlend"&&hierarchy.Single(s=>s.key=="RVK_SnowPowder").OptionDepth==1,"Unused terrain options stay hidden while SharedGround+ options nest beneath its mode",checks);
    Capture(window,Path.Combine(root,"graphics-categories.png"));
    double settingsHeight=settings.ActualHeight;var expand=(Button)window.FindName("FocusSettingsButton");expand.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));window.UpdateLayout();
    Check(settings.ActualHeight>settingsHeight+80&&((FrameworkElement)window.FindName("PresetControls")).Visibility==Visibility.Collapsed,"Expand settings gives the options more vertical space without leaving the category",checks);
    expand.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));window.UpdateLayout();Check(((FrameworkElement)window.FindName("PresetControls")).Visibility==Visibility.Visible,"Preset controls can be restored after expanding settings",checks);
    var search=(TextBox)window.FindName("Search");
    filter.SelectedItem="Plants";search.Text="no-such-graphics-setting";
    Check(settings.Items.Count==0&&((TextBlock)window.FindName("NoSettingsMessage")).Visibility==Visibility.Visible&&filter.Visibility==Visibility.Visible,"An empty search keeps category navigation and explains how to find settings",checks);
    search.Text="grass";Check(settings.Items.Count>0&&settings.Items.Cast<Setting>().All(s=>s.Category=="Plants"),"Search works within the selected sidebar category",checks);search.Text="";
    window.Width=window.MinWidth;window.Height=window.MinHeight;window.UpdateLayout();await Task.Delay(50);Capture(window,Path.Combine(root,"graphics-sidebar-small.png"));
    var settingsBounds=settings.TransformToAncestor(window).TransformBounds(new Rect(settings.RenderSize));
    Check(settingsBounds.Width>450&&settingsBounds.Right<=window.ActualWidth&&filter.ActualWidth>100,"Sidebar and settings fit the smallest supported window",checks);
    window.Width=1080;window.Height=740;filter.SelectedItem="All settings";window.UpdateLayout();
    foreach(string scope in new[]{"All settings","Common settings","Terrain & rocks"}){filter.SelectedItem=scope;foreach(string key in new[]{"RVK_GroundOn","RVK_ImprovedTiles"}){search.Text=key;Check(settings.Items.Count==0,"Hidden option stays out of search: "+scope+" / "+key,checks);}}
    filter.SelectedItem="All settings";search.Text="Distant grass";grouped=(System.Windows.Data.ListCollectionView)settings.ItemsSource;
    Check(settings.Items.Count==1&&((Setting)settings.Items[0]).key=="RVK_GrassFar"&&grouped.Groups.Count==1&&((System.Windows.Data.CollectionViewGroup)grouped.Groups[0]).Name.Equals("Plants"),"Search keeps the matching setting inside its category",checks);search.Text="";
    filter.SelectedItem="World & distance";settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(s=>s.key=="RVK_ShipLightPower"));window.UpdateLayout();await Task.Delay(60);
    Func<string,double> labelLeft=key=>{settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(x=>x.key==key));window.UpdateLayout();var r=Descendants(settings).OfType<SettingRow>().Single(x=>((Setting)x.DataContext).key==key);var label=Descendants(r).OfType<TextBlock>().First(t=>t.Text==((Setting)r.DataContext).Title);return label.TransformToAncestor(window).Transform(new Point()).X;};
    Check(labelLeft("RVK_FarScenery")<labelLeft("RVK_FullScenery")&&labelLeft("RVK_FullScenery")<labelLeft("RVK_SceneryFill"),"The actual setting labels visibly indent at each nested level",checks);
    settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(s=>s.key=="RVK_FarScenery"));window.UpdateLayout();Capture(window,Path.Combine(root,"settings-hierarchy.png"));filter.SelectedItem="Plants";window.UpdateLayout();
    Check(((ScrollViewer)settings.Template.FindName("SettingsScroll",settings)).VerticalOffset==0,"Changing categories starts at the category heading instead of retaining the previous scroll position",checks);Capture(window,Path.Combine(root,"plants-hierarchy.png"));
    filter.SelectedItem="New options";window.UpdateLayout();await Task.Delay(50);var rows=Descendants(window).OfType<SettingRow>().ToList();var vivid=rows.FirstOrDefault(r=>(r.DataContext as Setting)?.key=="RVK_VividTone");Check(vivid!=null,"New options filter realizes the pending graphics row",checks);Check(((Setting)vivid.DataContext).NeedsReview&&Descendants(vivid).OfType<TextBlock>().Any(t=>t.Foreground==System.Windows.Media.Brushes.Salmon),"New option is visible and marked red in the real graphics row",checks);
    Capture(window,Path.Combine(root,"new-options.png"));var keep=Descendants(vivid).OfType<Button>().Single(b=>Convert.ToString(b.Content)=="Keep current value");keep.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));await Task.Delay(600);Check(!((Setting)vivid.DataContext).NeedsReview&&!new PresetStore(App.StateRoot).Missing(client,catalog).Contains("RVK_VividTone"),"Keep current value saves and clears the red mark in the real UI",checks);Check(Descendants(vivid).OfType<TextBlock>().Any(t=>t.Text==((Setting)vivid.DataContext).Title&&((SolidColorBrush)t.Foreground).Color==Color.FromRgb(231,235,235)),"Reviewed option restores the readable normal text colour",checks);
    filter.SelectedItem="Audio";window.UpdateLayout();await Task.Delay(100);
    var soundRow=Descendants(window).OfType<SettingRow>().Single(r=>(r.DataContext as Setting)?.key=="RVK_ReworkSound");
    var soundToggle=Descendants(soundRow).OfType<CheckBox>().Single();
    var volumeRow=Descendants(window).OfType<SettingRow>().Single(r=>(r.DataContext as Setting)?.key=="RVK_SoundVol");
    var volume=Descendants(volumeRow).OfType<Slider>().Single();
    Check(Math.Abs(volume.Value-.6)<.001,"Ambience volume starts at its conservative default in the actual Audio control",checks);
    volume.Value=.25;await Task.Delay(600);
    Check(Math.Abs(((Setting)volumeRow.DataContext).Value-.25)<.001,"Ambience volume can be adjusted independently",checks);
    Check(soundToggle.IsChecked==false&&Convert.ToString(soundToggle.Content)=="Off","Reworked Sound is visible and starts Off in the actual Audio control",checks);
    Capture(window,Path.Combine(root,"reworked-sound-off.png"));
    soundToggle.IsChecked=true;await Task.Delay(600);Check(((Setting)soundRow.DataContext).Value==1&&Convert.ToString(soundToggle.Content)=="On","Reworked Sound supports an explicit On choice",checks);
    soundToggle.IsChecked=false;await Task.Delay(600);Check(((Setting)soundRow.DataContext).Value==0&&Convert.ToString(soundToggle.Content)=="Off","Reworked Sound returns to Off",checks);
    var retained=new SettingsStore(client,catalog.settings).Read();Check(retained["RVK_GroundOn"]=="1"&&retained["RVK_ImprovedTiles"]=="1","Hiding options preserves their saved values while other settings are edited",checks);
    Check(retained["RVK_TerraBlend"]=="1.5","Opening and editing other settings preserves a legacy fractional terrain value",checks);
    Check(hierarchy.Single(s=>s.key=="RVK_GroundTess").OptionParent=="RVK_TerraBlend"&&hierarchy.Single(s=>s.key=="RVK_CliffDepth").Title.StartsWith("SharedGround+ "),"SG+ snow geometry controls remain visible and grouped",checks);
    filter.SelectedItem="Terrain & rocks";window.UpdateLayout();await Task.Delay(50);
    var terrainRows=Descendants(settings).OfType<SettingRow>().ToList();var terrain=terrainRows.Single(r=>((Setting)r.DataContext).key=="RVK_TerraBlend");var modePicker=Descendants(terrain).OfType<ComboBox>().Single();
    Check(modePicker.Items.Cast<Choice>().Take(3).Select(c=>c.Label).SequenceEqual(new[]{"Original","Shared Ground","SharedGround+"})&&((Choice)modePicker.SelectedItem).Value==1.5&&Descendants(terrain).OfType<Slider>().Count()==0,"Terrain uses named choices and honestly retains an existing custom value",checks);
    modePicker.SelectedItem=modePicker.Items.Cast<Choice>().Single(c=>c.Value==2);await Task.Delay(600);
    retained=new SettingsStore(client,catalog.settings).Read();Check(retained["RVK_TerraBlend"]=="2"&&retained["RVK_GroundOn"]=="0"&&retained["RVK_ImprovedTiles"]=="1","Choosing SharedGround+ writes its original numeric mode and clears only the conflicting legacy override",checks);
    Check(settings.Items.Cast<Setting>().Where(s=>s.OptionParent=="RVK_TerraBlend").All(s=>s.Title.StartsWith("SharedGround+ "))&&settings.Items.Cast<Setting>().Any(s=>s.key=="RVK_GroundRocks")&&settings.Items.Cast<Setting>().Any(s=>s.key=="RVK_GroundGrain"),"SharedGround+ controls stay visible with clear names",checks);
    Capture(window,Path.Combine(root,"shared-ground-options.png"));
    foreach(string key in new[]{"RVK_WaterQual","RVK_SmokeQual"}){var quality=hierarchy.Single(s=>s.key==key);filter.SelectedItem=quality.Category;settings.ScrollIntoView(quality);window.UpdateLayout();await Task.Delay(20);var qualityRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key==key);Check(Descendants(qualityRow).OfType<ComboBox>().Single().Items.Cast<Choice>().Select(c=>c.Label).SequenceEqual(new[]{"Low","Medium","High"}),quality.Title+" offers named choices",checks);}
    filter.SelectedItem="Display & performance";var upscaler=hierarchy.Single(s=>s.key=="RVK_Upscaler");settings.ScrollIntoView(upscaler);window.UpdateLayout();await Task.Delay(20);
    var upscalerRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key=="RVK_Upscaler");
    Check(Descendants(upscalerRow).OfType<ComboBox>().Single().Items.Cast<Choice>().Select(c=>c.Label).SequenceEqual(new[]{"Built-in TAA","AMD FSR 2.2","AMD FSR 3.1"}),"Display & performance shows the named upscalers in the drop-down",checks);
    filter.SelectedItem="Plants";window.UpdateLayout();await Task.Delay(30);
    settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(s=>s.key=="RVK_TreeFar"));window.UpdateLayout();await Task.Delay(30);
    var farTreeRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key=="RVK_TreeFar");
    Check(((Setting)farTreeRow.DataContext).Title=="Enhanced distant trees"&&Descendants(farTreeRow).OfType<CheckBox>().Single().IsChecked==true,"Distant enhanced trees is visible and defaults on under Plants",checks);
    settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(s=>s.key=="RVK_TreeFade"));window.UpdateLayout();await Task.Delay(30);
    var fadeTreeRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key=="RVK_TreeFade");
    Check(((Setting)fadeTreeRow.DataContext).Title=="Smooth tree transitions"&&Descendants(fadeTreeRow).OfType<CheckBox>().Single().IsChecked==true,"Smooth tree transitions is visible and enabled by default",checks);
    filter.SelectedItem="Sky & sunlight";window.UpdateLayout();await Task.Delay(30);
    var sunlightRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key=="RVK_DayCycle");
    Check(((Setting)sunlightRow.DataContext).Title=="Sunlight"&&Descendants(sunlightRow).OfType<ComboBox>().Single().Items.Cast<Choice>().Select(c=>c.Label).SequenceEqual(new[]{"Original","Enhanced Daylight (happier)"}),"Sunlight offers Original and Enhanced Daylight (happier)",checks);
    window.SetUpdateNotice(true,"Horizon test update is available.");window.UpdateLayout();Check(((FrameworkElement)window.FindName("UpdateNotice")).Visibility==Visibility.Visible,"Available update notice is visible on Graphics",checks);var updateLink=Descendants(window.FindName("UpdateNotice") as DependencyObject).OfType<Button>().Single();updateLink.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));Check(((FrameworkElement)window.FindName("UpdatesPage")).Visibility==Visibility.Visible,"Update notice link opens Updates",checks);
    Check(((FrameworkElement)window.FindName("UpdateNotice")).Visibility==Visibility.Collapsed,"Updates does not advertise a View updates button on itself",checks);
    window.PreviewPage("About");Check(window.FindName("AboutPage") is ScrollViewer&&((ItemsControl)window.FindName("FeatureCards")).Items.Count>=12,"About is scrollable and exposes the feature overview",checks);
    window.PreviewPage("Graphics");filter.SelectedItem="Look & atmosphere";Check(settings.Items.Count>30&&settings.Items.Cast<Setting>().All(StyleProfiles.Includes),"Customize look opens the lighting and atmosphere editor",checks);
    await Task.Delay(600);string guidanceBefore=File.ReadAllText(Path.Combine(client,"randy-vk.ini"));
    settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(s=>s.key=="RVK_PtLight"));window.UpdateLayout();await Task.Delay(60);
    var lampRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key=="RVK_PtLight");var lampSetting=(Setting)lampRow.DataContext;var lampPicker=Descendants(lampRow).OfType<ComboBox>().Single();
    Check(Descendants(lampRow).OfType<SettingIllustration>().Count()==1&&Descendants(lampRow).OfType<TextBlock>().Any(t=>t.Text=="Illustration")&&Descendants(lampRow).OfType<TextBlock>().Any(t=>t.Text.Contains("illuminate the world")),"Lamp setting explains its visible effect and labels its teaching illustration",checks);
    Check(!Descendants(lampRow).OfType<Slider>().Single().IsVisible&&lampPicker.IsVisible,"Named levels are shown first while the exact slider starts folded away",checks);
    Check(File.ReadAllText(Path.Combine(client,"randy-vk.ini"))==guidanceBefore,"Binding the guided settings never rewrites game preferences",checks);
    lampPicker.SelectedItem=lampPicker.Items.Cast<Choice>().Single(c=>c.Value==.5);await Task.Delay(600);
    Check(new SettingsStore(client,catalog.settings).Read()["RVK_PtLight"]=="0.5","Choosing Brighter saves the correct lamp intensity through the actual control",checks);
    lampSetting.Value=.7;Check(((Choice)lampPicker.SelectedItem).Label.StartsWith("Custom")&&Math.Abs(((Choice)lampPicker.SelectedItem).Value-.7)<1e-9,"An in-between value stays honestly labelled Custom instead of snapping to a named level",checks);
    Descendants(lampRow).OfType<Button>().Single(b=>Convert.ToString(b.Content).StartsWith("Fine tune")).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));window.UpdateLayout();Check(Descendants(lampRow).OfType<Slider>().Single().IsVisible,"Fine tune reveals the precise controls",checks);
    Descendants(lampRow).OfType<Button>().Single(b=>Convert.ToString(b.Content)=="Reset").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));await Task.Delay(600);Check(Math.Abs(lampSetting.Value-lampSetting.defaultValue)<1e-9&&new SettingsStore(client,catalog.settings).Read()["RVK_PtLight"]==lampSetting.Serialize(lampSetting.defaultValue),"Reset restores and saves the actual lamp default",checks);
    settings.ScrollIntoView(settings.Items.Cast<Setting>().Single(s=>s.key=="RVK_StylePower"));window.UpdateLayout();await Task.Delay(50);var powerRow=Descendants(settings).OfType<SettingRow>().Single(r=>((Setting)r.DataContext).key=="RVK_StylePower");
    Descendants(powerRow).OfType<Button>().Single(b=>Convert.ToString(b.Content).StartsWith("Fine tune")).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));window.UpdateLayout();var exact=Descendants(powerRow).OfType<TextBox>().Single();exact.Text="50%";exact.RaiseEvent(new System.Windows.Input.KeyboardFocusChangedEventArgs(System.Windows.Input.Keyboard.PrimaryDevice,0,exact,null){RoutedEvent=System.Windows.Input.Keyboard.LostKeyboardFocusEvent});await Task.Delay(600);
    Check(new SettingsStore(client,catalog.settings).Read()["RVK_StylePower"]=="0.5","Percentage fine tuning saves the renderer's original normalized value",checks);
    var lookPicker=(ComboBox)window.FindName("StylePicker");lookPicker.SelectedItem=lookPicker.Items.OfType<Choice>().Single(c=>c.Value==1);await Task.Delay(450);Check(new SettingsStore(client,catalog.settings).Read()["RVK_VisualStyle"]=="1","World-style picker saves through the real UI",checks);
    lookPicker.SelectedItem=lookPicker.Items.OfType<Choice>().Single(c=>c.Value==2);await Task.Delay(450);Check(new SettingsStore(client,catalog.settings).Read()["RVK_VisualStyle"]=="2","Copper Sky saves as its own world style",checks);
    window.PreviewPage("Updates");Capture(window,Path.Combine(root,"updates-notice.png"));window.PreviewPage("Patch notes");window.UpdateLayout();var notes=(ItemsControl)window.FindName("PatchNotesCards");var versions=notes.Items.Cast<ReleaseNote>().ToList();
    Check(((FrameworkElement)window.FindName("PatchNotesPage")).Visibility==Visibility.Visible&&versions[0].Title=="Rubi-Ka Horizon "+SetupService.Version,"Patch notes page leads with this release",checks);
    Check(versions.Count>=6&&versions.Select(n=>n.Title).Distinct().Count()==versions.Count&&versions.All(n=>n.Body.Length>0)&&versions.Any(n=>n.Title=="Rubi-Ka Horizon 0.8.2")&&versions.Single(n=>n.Title=="Rubi-Ka Horizon 0.8.0").Body.Contains("Minimize to system tray"),"Each release has a separate card with its complete version-specific notes",checks);
    Check(Descendants(notes).OfType<Border>().Count(b=>b.DataContext is ReleaseNote&&b.BorderThickness.Left==1&&b.CornerRadius.TopLeft==0)==versions.Count,"Every version renders in a simple rectangular bordered card",checks);Capture(window,Path.Combine(root,"patch-notes.png"));
    window.PreviewPage("Display");Check(((TextBlock)window.FindName("PageTitle")).Text=="Display Settings"&&Descendants(window.FindName("Navigation") as DependencyObject).OfType<TextBlock>().Any(t=>t.Text=="Display Settings"),"Display Settings appears in both navigation and the page title",checks);Capture(window,Path.Combine(root,"display-settings.png"));
    window.PreviewPage("Suggestions");window.UpdateLayout();await Task.Delay(50);((TextBox)window.FindName("SuggestionTitle")).Text="Test feature idea";((TextBox)window.FindName("SuggestionDescription")).Text="A prepared suggestion, never transmitted.";var prepare=Descendants(window.FindName("SuggestionsPage") as DependencyObject).OfType<Button>().Single(b=>Convert.ToString(b.Content)=="Prepare suggestion");prepare.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));string preview=((TextBox)window.FindName("SuggestionPreview")).Text;Check(preview.Contains("never transmitted")&&!preview.Contains("--- horizon-")&&((Button)window.FindName("SendSuggestionButton")).IsEnabled,"Suggestions prepare reviewable text without collecting logs or sending it",checks);
    Capture(window,Path.Combine(root,"suggestions.png"));
    var suggestionTitle=(TextBox)window.FindName("SuggestionTitle");var suggestionDescription=(TextBox)window.FindName("SuggestionDescription");var suggestionPreview=(TextBox)window.FindName("SuggestionPreview");
    var sendSuggestion=(Button)window.FindName("SendSuggestionButton");var saveSuggestion=(Button)window.FindName("SaveSuggestionButton");var suggestionMessage=(TextBlock)window.FindName("SuggestionMessage");
    int suggestionRequests=0;string acceptedSuggestionId="";var suggestionReply=new TaskCompletionSource<string>();
    window.SuggestionSender=(report,cancel)=>{suggestionRequests++;acceptedSuggestionId=report.Id;return suggestionReply.Task;};
    sendSuggestion.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));sendSuggestion.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));prepare.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    Check(suggestionRequests==1&&!sendSuggestion.IsEnabled&&!prepare.IsEnabled&&!suggestionTitle.IsEnabled&&!suggestionDescription.IsEnabled&&Convert.ToString(sendSuggestion.Content)=="Sending…","Suggestions prevent duplicate sends and changes while the reviewed submission is in flight",checks);
    suggestionReply.SetResult("Suggestion accepted.");await Task.Delay(50);
    Check(suggestionTitle.Text==""&&suggestionDescription.Text==""&&suggestionPreview.Text==""&&suggestionPreview.Visibility==Visibility.Collapsed&&!sendSuggestion.IsEnabled&&Convert.ToString(sendSuggestion.Content)=="Suggestion sent","Successful suggestion clears the form and review, and visibly disables sending it again",checks);
    Check(prepare.IsEnabled&&suggestionTitle.IsEnabled&&suggestionDescription.IsEnabled&&saveSuggestion.IsEnabled&&suggestionMessage.Text.Contains("has been sent"),"Accepted suggestion keeps its saved ZIP and permits preparing another idea",checks);
    Capture(window,Path.Combine(root,"suggestion-sent.png"));
    for(int i=0;i<3;i++)sendSuggestion.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    Check(suggestionRequests==1,"Repeated clicks cannot resend an accepted suggestion even when its click handler is raised directly",checks);
    suggestionTitle.Text="Another idea";suggestionDescription.Text="A failed request keeps this draft.";
    Check(!sendSuggestion.IsEnabled&&Convert.ToString(sendSuggestion.Content)=="Send suggestion","A new idea resets the button and requires a fresh review",checks);
    prepare.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));suggestionDescription.Text+=" Revised before sending.";
    sendSuggestion.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    Check(suggestionRequests==1&&!sendSuggestion.IsEnabled&&suggestionPreview.Visibility==Visibility.Collapsed,"Editing a prepared suggestion invalidates its review and prevents sending stale text",checks);
    prepare.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));string retrySuggestionId="";
    window.SuggestionSender=(report,cancel)=>{suggestionRequests++;retrySuggestionId=report.Id;throw new IOException("Test service unavailable");};
    sendSuggestion.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));await Task.Delay(20);
    Check(sendSuggestion.IsEnabled&&prepare.IsEnabled&&suggestionTitle.IsEnabled&&suggestionDescription.IsEnabled&&suggestionDescription.Text.Contains("failed request")&&suggestionPreview.Text.Contains("Revised before sending")&&Convert.ToString(sendSuggestion.Content)=="Retry suggestion"&&suggestionMessage.Text.Contains("unavailable"),"Failed suggestion keeps its draft and reviewed text and offers retry without claiming success",checks);
    Capture(window,Path.Combine(root,"suggestion-retry.png"));
    window.SuggestionSender=(report,cancel)=>{suggestionRequests++;Check(report.Id==retrySuggestionId&&report.Id!=acceptedSuggestionId,"Suggestion retries keep the same submission ID while a new idea gets a fresh ID",checks);return Task.FromResult("Suggestion accepted.");};
    sendSuggestion.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));await Task.Delay(20);
    Check(suggestionRequests==3&&!sendSuggestion.IsEnabled&&suggestionTitle.Text==""&&suggestionDescription.Text=="","Successful retry clears the suggestion and prevents another send",checks);
    window.PreviewPage("Report issue");var title=(TextBox)window.FindName("IssueTitle");var description=(TextBox)window.FindName("IssueDescription");var logs=(CheckBox)window.FindName("IncludeLogs");var prepareReport=(Button)window.FindName("PrepareReportButton");var sendReport=(Button)window.FindName("SendReportButton");var zip=(Button)window.FindName("OpenReportButton");var message=(TextBlock)window.FindName("ReportMessage");
    title.Text="Report flow test";description.Text="Never transmitted.";logs.IsChecked=false;prepareReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    int requests=0;string reportId="";var reply=new TaskCompletionSource<string>();window.ReportSender=(report,cancel)=>{requests++;reportId=report.Id;return reply.Task;};
    sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));prepareReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    Check(requests==1&&!sendReport.IsEnabled&&!prepareReport.IsEnabled&&!title.IsEnabled,"In-flight reports prevent double sending and lock the reviewed fields",checks);
    reply.SetResult("Report accepted for email. Thank you.");await Task.Delay(50);
    Check(Convert.ToString(sendReport.Content)=="Send a New Report"&&sendReport.IsEnabled&&!prepareReport.IsEnabled&&zip.IsEnabled&&!description.IsEnabled,"Accepted report offers a new form and keeps the saved ZIP without offering another send",checks);
    Check(message.FontWeight==FontWeights.Bold&&message.Foreground==Brushes.LightCoral&&message.Text.Contains("has been sent"),"Accepted report is prominent, red and explicitly confirms completion",checks);Capture(window,Path.Combine(root,"report-accepted.png"));
    prepareReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    Check(requests==1&&title.Text==""&&description.Text==""&&logs.IsChecked==true&&prepareReport.IsEnabled&&!sendReport.IsEnabled&&!zip.IsEnabled&&((TextBox)window.FindName("ReportPreview")).Text=="","New report clears fields and review without resending the accepted report",checks);
    title.Text="Retry test";description.Text="A failed request keeps its reviewed report.";prepareReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));string firstRetryId="";
    window.ReportSender=(report,cancel)=>{requests++;firstRetryId=report.Id;throw new IOException("Test service unavailable");};sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));await Task.Delay(20);
    Check(sendReport.IsEnabled&&title.IsEnabled&&description.Text.Contains("failed request")&&message.Text.Contains("unavailable")&&Convert.ToString(sendReport.Content)=="Send report","Failed send keeps the form and permits retry instead of showing success",checks);
    window.ReportSender=(report,cancel)=>{Check(report.Id==firstRetryId&&report.Id!=reportId,"Retry retains the prepared ID while a new report gets a fresh ID",checks);return Task.FromResult("Report accepted.");};sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));await Task.Delay(20);
    sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    description.Text="Existing unsent details.";
    var reportPreview=(TextBox)window.FindName("ReportPreview");
    string setupFolder=Path.Combine(Path.GetTempPath(),"AO-VK-Setup-Logs");
    Directory.CreateDirectory(setupFolder);
    string gpuLog=Path.Combine(setupFolder,"gpu-"+Guid.NewGuid().ToString("N")+".log");
    string gpuErrors=Path.ChangeExtension(gpuLog,".error.log");
    try{
     File.WriteAllText(gpuLog,"GPU candidate fixture was skipped\npassword=private-fixture-value");
     File.WriteAllText(gpuErrors,"Missing Vulkan extension fixture");
     int prompts=0,setupSends=0;
     window.ReportSender=(report,cancel)=>{setupSends++;return Task.FromResult("Report accepted.");};
     window.ClientClosedCheck=path=>{};
     window.GraphicsSetupRunner=(action,path,edition,progress,skip)=>{throw new IOException("Fixture graphics preparation failed. See "+gpuLog+".");};
     window.ConfirmSetupReport=text=>{prompts++;return false;};
     ((RadioButton)window.FindName("LiteChoice")).IsChecked=true;
     int reportCount=Directory.GetDirectories(Path.Combine(root,"reports")).Length;
     await window.Operation("Repair");
     Check(prompts==1&&setupSends==0&&description.Text=="Existing unsent details."&&Directory.GetDirectories(Path.Combine(root,"reports")).Length==reportCount,
       "Declining a setup report preserves the existing draft and creates no report",checks);
     window.ConfirmSetupReport=text=>{prompts++;return text.Contains("review an issue report");};
     await window.Operation("Repair");
     Check(prompts==2&&setupSends==0&&sendReport.IsEnabled&&reportPreview.Text.Contains("Setup action: Repair")&&reportPreview.Text.Contains("Existing unsent details."),
       "Accepting a setup report opens the existing review with the failure details and sends nothing",checks);
     Check(reportPreview.Text.Contains("GPU candidate fixture was skipped")&&reportPreview.Text.Contains("Missing Vulkan extension fixture")&&!reportPreview.Text.Contains("private-fixture-value"),
       "The setup report includes redacted excerpts from both GPU preparation logs",checks);
     Check(IssueReports.SetupGpuLog("See "+Path.Combine(root,Path.GetFileName(gpuLog))+".").Length==0,
       "Setup reports disregard matching filenames outside the setup log folder",checks);
     logs.IsChecked=false;
     sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
     Check(setupSends==0,"Changing the log option requires review again",checks);
     prepareReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
     Check(!reportPreview.Text.Contains("Missing Vulkan extension fixture"),"Setup reports can be sent without diagnostic excerpts",checks);
     sendReport.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
     Check(setupSends==1,"Only Send report submits the reviewed setup report",checks);
    }finally{
     File.Delete(gpuLog);File.Delete(gpuErrors);
    }
    window.PreviewPage("Graphics");filter.SelectedItem="All settings";window.Width=920;window.Height=610;Capture(window,Path.Combine(root,"graphics-minimum.png"));
    var trayOption=(System.Windows.Controls.CheckBox)window.FindName("MinimizeToTrayOption");trayOption.IsChecked=true;trayOption.RaiseEvent(new RoutedEventArgs(System.Windows.Controls.Primitives.ButtonBase.ClickEvent));
    Check(window.MinimizeToTrayEnabled,"Feature fixture explicitly opts into tray minimization through its real control",checks);
    window.WindowState=WindowState.Minimized;await Task.Delay(100);Check(window.TrayLaunchEnabled,"Tray menu includes Launch Anarchy Online for the selected ready client",checks);
    File.WriteAllText(Path.Combine(root,"FEATURE-UI-RESULTS.json"),new JavaScriptSerializer().Serialize(new{result="passed",checks,suggestionsSent=false,gameLaunched=false,retailClientsChanged=false}));
   }finally{window.Close();}
  }
 }
}

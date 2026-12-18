using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;

namespace Horizon {
 public partial class MainWindow {
  sealed class DisplayModeChoice {public string Value,Label;public override string ToString(){return Label;}}
  List<DisplayMonitor> displayMonitors;
  internal Func<List<DisplayMonitor>> ReadDisplayMonitors=DisplayDiscovery.Read;
  internal Func<List<GraphicsCard>> ReadGraphicsCards;
  internal Action<string,int> WriteWindowsGpuPreference=WindowsGameGpuPreference.Set;
  List<GraphicsCard> graphicsCards=new List<GraphicsCard>{new GraphicsCard()};
  bool findingGraphicsCards,applyingWindowsGpuPreference;
  bool loadingDisplay,displayDirty,displayLoaded;
  void InitializeDisplay(){
   DisplayMode.ItemsSource=new[]{new DisplayModeChoice{Value="Game",Label="Use game setting (default)"},new DisplayModeChoice{Value="Windowed",Label="Windowed"},new DisplayModeChoice{Value="Borderless",Label="Borderless"}};
   DisplayMode.SelectedIndex=0;RefreshDisplayPreferences();
  }
  void RefreshDisplayPreferences(){
   loadingDisplay=true;displayLoaded=false;displayDirty=false;
   try{
    var value=store==null?new DisplayPreferences():DisplayPreferences.Read(store);
    displayMonitors=ReadDisplayMonitors();
    PopulateGraphicsCards(value.GPU);
    if(!displayMonitors.Any(x=>x.Device.Equals(value.Monitor,StringComparison.OrdinalIgnoreCase)))displayMonitors.Add(new DisplayMonitor{Device=value.Monitor,Label=value.Monitor+" (disconnected — choose another monitor)",Available=false});
    DisplayMode.SelectedItem=((IEnumerable<DisplayModeChoice>)DisplayMode.ItemsSource).Single(x=>x.Value==value.Mode);
    DisplayMonitorPicker.ItemsSource=displayMonitors;
    DisplayMonitorPicker.SelectedItem=displayMonitors.First(x=>x.Device.Equals(value.Monitor,StringComparison.OrdinalIgnoreCase));
    PopulateDisplaySizes(value.Width,value.Height);displayLoaded=true;
    DisplaySaveState.Text=store==null?"Choose an AO folder to edit its display settings.":"Saved choices for this AO folder. Changes take effect after restarting AO.";
    WindowsGpuState.Text="";
   }catch(Exception ex){DisplaySaveState.Text="Could not read display settings: "+ex.Message;}
   finally{loadingDisplay=false;UpdateDisplayState();}
  }
  void PopulateGraphicsCards(string selection){
   var cards=(ReadGraphicsCards?.Invoke()??graphicsCards).ToList();
   if(!cards.Any(x=>x.Id==selection))cards.Add(new GraphicsCard{Id=selection,Name="Previously selected card (unavailable)",Available=false});
   GpuPicker.ItemsSource=cards;
   GpuPicker.SelectedItem=cards.First(x=>x.Id==selection);
  }
  async void RefreshGraphicsCards(){
   if(findingGraphicsCards||ReadGraphicsCards!=null)return;
   string folder=store==null?"":client;
   findingGraphicsCards=true;
   GpuPickerHelp.Text="Checking Windows and the game's graphics drivers…";
   try{
    graphicsCards=await Task.Run(()=>GpuDiscovery.Read(GamePrefersHighPerformance(folder)));
    string selection=(GpuPicker.SelectedItem as GraphicsCard)?.Id??"";
    loadingDisplay=true;
    try{PopulateGraphicsCards(selection);}finally{loadingDisplay=false;}
    GpuPickerHelp.Text=graphicsCards.Any(card=>card.Id==null)
     ?"Unavailable cards are listed for reference. A card needs a 32-bit Vulkan 1.3 driver to run Horizon."
     :"Automatic prefers a compatible dedicated card.";
   }catch(Exception ex){
    App.Trace("GPU discovery: "+ex.Message);
    GpuPickerHelp.Text="Could not refresh the graphics cards. Automatic uses the game's available drivers.";
   }finally{findingGraphicsCards=false;UpdateDisplayState();}
  }
  static bool GamePrefersHighPerformance(string folder){
   if(string.IsNullOrEmpty(folder))return false;
   try{return WindowsGameGpuPreference.UsesHighPerformance(WindowsGameGpuPreference.GameExecutable(folder));}
   catch(Exception ex)when(ex is IOException||ex is UnauthorizedAccessException||ex is System.Security.SecurityException){
    App.Trace("Could not read AO's Windows GPU preference: "+ex.Message);
    return false;
   }
  }
  void PopulateDisplaySizes(int width,int height){
   var monitor=DisplayMonitorPicker.SelectedItem as DisplayMonitor;
   var mode=DisplayMode.SelectedItem as DisplayModeChoice;
   if(mode!=null&&mode.Value=="Borderless"){DisplayResolution.ItemsSource=new[]{new DisplaySize{Label="Current desktop size (borderless)"}};DisplayResolution.SelectedIndex=0;return;}
   // Automatic follows AO's window, which may be on another monitor.
   var sizes=new List<DisplaySize>{new DisplaySize()};
   if(monitor!=null&&monitor.Device.Length>0&&monitor.Available)sizes.AddRange(monitor.Sizes);
   var selected=sizes.FirstOrDefault(x=>x.Width==width&&x.Height==height);
   if(selected==null){selected=new DisplaySize{Width=width,Height=height,Available=false};sizes.Add(selected);}
   DisplayResolution.ItemsSource=sizes;DisplayResolution.SelectedItem=selected;
  }
  void UpdateDisplayState(){
   if(DisplayMode==null||DisplayMonitorPicker==null)return;
   var mode=DisplayMode.SelectedItem as DisplayModeChoice;var monitor=DisplayMonitorPicker.SelectedItem as DisplayMonitor;var size=DisplayResolution.SelectedItem as DisplaySize;
   bool edit=store!=null&&!busy&&displayLoaded,game=mode==null||mode.Value=="Game",borderless=mode!=null&&mode.Value=="Borderless";
   DisplayMode.IsEnabled=edit;DisplayMonitorPicker.IsEnabled=edit&&!game;
   GpuPicker.IsEnabled=edit;
   WindowsHighPerformanceButton.IsEnabled=WindowsDefaultGpuButton.IsEnabled=edit&&!applyingWindowsGpuPreference;
   DisplayResolution.IsEnabled=edit&&!game&&!borderless&&monitor!=null&&monitor.Device.Length>0&&monitor.Available;
   SaveDisplayButton.IsEnabled=edit&&displayDirty&&(game||(monitor!=null&&monitor.Available&&(borderless||(size!=null&&size.Available))));
   DisplayModeHelp.Text=game?"Uses AO's current window and resolution settings.":borderless?"Fills the selected monitor at its desktop resolution.":monitor==null||monitor.Device.Length==0?"Choose a monitor to set the window resolution.":"Choose a resolution supported by this monitor.";
  }
  void DisplayEdited(){if(loadingDisplay||!displayLoaded)return;displayDirty=true;DisplaySaveState.Text="Not saved. Save for this AO folder, then restart AO.";UpdateDisplayState();}
  void DisplayMode_Changed(object sender,SelectionChangedEventArgs e){if(loadingDisplay)return;loadingDisplay=true;try{PopulateDisplaySizes(0,0);}finally{loadingDisplay=false;}DisplayEdited();}
  void DisplayResolution_Changed(object sender,SelectionChangedEventArgs e){DisplayEdited();}
  void DisplayMonitor_Changed(object sender,SelectionChangedEventArgs e){if(loadingDisplay)return;loadingDisplay=true;try{PopulateDisplaySizes(0,0);}finally{loadingDisplay=false;}DisplayEdited();}
  void SaveDisplay_Click(object sender,RoutedEventArgs e){
   if(store==null||busy||!SaveDisplayButton.IsEnabled)return;
   try{
    var mode=(DisplayModeChoice)DisplayMode.SelectedItem;var monitor=DisplayMonitorPicker.SelectedItem as DisplayMonitor;var size=DisplayResolution.SelectedItem as DisplaySize;
    var value=new DisplayPreferences{Mode=mode.Value,Monitor=mode.Value=="Game"?"":monitor?.Device??"",Width=mode.Value=="Windowed"?size?.Width??0:0,Height=mode.Value=="Windowed"?size?.Height??0:0};
    value.GPU=(GpuPicker.SelectedItem as GraphicsCard)?.Id??DisplayPreferences.Read(store).GPU;store.SaveDisplay(value);
    if(value.Mode=="Game"){loadingDisplay=true;try{DisplayMonitorPicker.SelectedIndex=0;PopulateDisplaySizes(0,0);}finally{loadingDisplay=false;}}
    displayDirty=false;DisplaySaveState.Text="Saved for this AO folder. Restart AO and its launcher to apply.";
    Status("Display settings saved — restart AO.","Your desktop, graphics preset and other AO folders are unchanged.");UpdateDisplayState();
   }catch(Exception ex){DisplaySaveState.Text="Display settings could not be saved: "+ex.Message;}
  }
  void RefreshDisplays_Click(object sender,RoutedEventArgs e){if(!busy){RefreshDisplayPreferences();RefreshGraphicsCards();}}
  async void WindowsHighPerformance_Click(object sender,RoutedEventArgs e){await ApplyWindowsGpuPreference(WindowsGameGpuPreference.HighPerformance);}
  async void WindowsDefaultGpu_Click(object sender,RoutedEventArgs e){await ApplyWindowsGpuPreference(WindowsGameGpuPreference.WindowsDefault);}
  async Task ApplyWindowsGpuPreference(int preference){
   if(store==null||busy||applyingWindowsGpuPreference)return;
   string folder=client;
   applyingWindowsGpuPreference=true;
   UpdateDisplayState();
   try{
    string executable=await Task.Run(()=>{
     string target=WindowsGameGpuPreference.GameExecutable(folder);
     WriteWindowsGpuPreference(target,preference);
     return target;
    });
    if(folder!=client)return;
    string installation=Path.GetFullPath(folder).TrimEnd(Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar);
    bool shared=!string.Equals(Path.GetDirectoryName(executable),installation,StringComparison.OrdinalIgnoreCase);
    WindowsGpuState.Text=(preference==WindowsGameGpuPreference.HighPerformance
     ?"Windows will prefer the high-performance GPU. Choose Automatic or the dedicated card above.":"Windows will choose the GPU when AO starts.")+
     (shared?" This applies to AO folders that share the same game executable.":"")+" Restart AO to apply.";
    RefreshGraphicsCards();
   }catch(Exception ex){if(folder==client)WindowsGpuState.Text=ex.Message;}
   finally{applyingWindowsGpuPreference=false;UpdateDisplayState();}
  }
  void Gpu_Changed(object sender,SelectionChangedEventArgs e){DisplayEdited();}
  internal void SelectDisplayClient(string folder){Choose(folder,false);}
 }
}

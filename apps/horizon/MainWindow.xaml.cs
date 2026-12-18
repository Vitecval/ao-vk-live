using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Threading;
using System.Web.Script.Serialization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;

namespace Horizon {
 public partial class MainWindow:Window {
  readonly Catalog catalog;
  readonly List<Setting> optionRows;
  SettingsStore store;
  readonly Dictionary<string,double> pending=new Dictionary<string,double>(StringComparer.OrdinalIgnoreCase);
  readonly DispatcherTimer saveTimer=new DispatcherTimer{Interval=TimeSpan.FromMilliseconds(350)};
  readonly DispatcherTimer refreshTimer=new DispatcherTimer{Interval=TimeSpan.FromSeconds(2)};
  readonly DispatcherTimer activityTimer=new DispatcherTimer{Interval=TimeSpan.FromSeconds(1)};
  readonly SetupActivity activity=new SetupActivity();
  System.Windows.Forms.NotifyIcon trayIcon;
  System.Drawing.Icon trayImage;
  WindowState trayRestoreState=WindowState.Normal;
  readonly Dictionary<string,Button> nav=new Dictionary<string,Button>();
  string client="";bool busy,ready;
  bool checkingUpdate,downloadingUpdate,graphicsUpdate,sendingReport,reportAccepted;HorizonRelease availableUpdate;string downloadedUpdate="";IssueReport preparedReport;
  string reportSetupClient,reportSetupGpuLog;
  internal Func<IssueReport,CancellationToken,Task<string>> ReportSender=IssueReports.Send;
  internal Func<string,bool> ConfirmSetupReport;
  internal Func<string,string,bool> ConfirmMaintenance;
  internal Func<string> AppInstaller=SetupService.InstallApp;
  internal Action<string> ClientClosedCheck=SetupService.AssertSelectedClientClosed;
  internal Func<string,string,string,Action<string,int>,bool,Task> GraphicsSetupRunner=SetupService.Run;
  internal Action<string,string> UpdatedProcessStarter=(file,args)=>Process.Start(new ProcessStartInfo(file,args){UseShellExecute=true});
  internal Action UpdateWindowCloser;
  internal Func<CancellationToken,Task<HorizonRelease>> ReleaseChecker=UpdateService.Check;
  internal Func<HorizonRelease,Action<long,long>,CancellationToken,Task<string>> ReleaseDownloader=UpdateService.Download;
  bool appUpdateExit;
  readonly CancellationTokenSource lifetime=new CancellationTokenSource();
  InstalledState detected;string detectedKey="";bool detecting,memoryEdited;
  bool MemoryChanged{get{return memoryEdited&&(detected==null||!detected.MemoryEnabled.HasValue||detected.MemoryEnabled.Value!=(MemoryOption.IsChecked==true));}}
  readonly string preferences=Path.Combine(App.StateRoot,"preferences.json");
  public MainWindow(){
   InitializeComponent();UpdateWindowCloser=Close;
   ConfirmSetupReport=message=>MessageBox.Show(this,message,"Horizon setup",MessageBoxButton.YesNo,MessageBoxImage.Question,MessageBoxResult.No)==MessageBoxResult.Yes;
   ConfirmMaintenance=(message,title)=>MessageBox.Show(this,message,title,MessageBoxButton.OKCancel,MessageBoxImage.Question)==MessageBoxResult.OK;
   App.Trace("Interface loaded");catalog=Catalog.Load();optionRows=catalog.OptionsInHierarchy();App.Trace("Settings catalogue loaded");
   foreach(var s in catalog.settings)s.Value=s.defaultValue;
   AddNav("Graphics","\uE713");AddNav("Display","\uE7F4","Display Settings");AddNav("Installation","\uE896");AddNav("Updates","\uE895");AddNav("Patch notes","\uE8A5");AddNav("Suggestions","\uE82F");AddNav("Report issue","\uE90A");AddNav("About","\uE946");
   SidebarVersion.Text=SetupService.Version+(App.LocalPreview?" · Preview":"");AboutVersion.Text="Version "+SetupService.Version+(App.LocalPreview?" · Local preview":"");CurrentVersionText.Text="Horizon "+SetupService.Version;
   SectionFilter.Items.Add("All settings");foreach(var section in optionRows.Select(x=>x.Category).Distinct())SectionFilter.Items.Add(section);SectionFilter.Items.Add("Common settings");SectionFilter.Items.Add("Keybinds");SectionFilter.SelectedIndex=0;
   SectionFilter.SizeChanged+=(s,e)=>{if(ready&&SectionFilter.SelectedItem!=null)SectionFilter.ScrollIntoView(SectionFilter.SelectedItem);};
   InitializePresets();InitializeDisplay();InitializeExperience();PatchNotesCards.ItemsSource=ReleaseNote.Parse(App.ResourceText("patch-notes.txt"));
   Search.ToolTip="Search "+catalog.settings.Count(x=>x.VisibleInOptions)+" graphics settings";
   saveTimer.Tick+=(s,e)=>{saveTimer.Stop();SavePending();};refreshTimer.Tick+=async(s,e)=>{if(!busy){RefreshSettings(false);await RefreshInstalled(false);UpdateState();}};
   activityTimer.Tick+=(s,e)=>OperationTiming.Text=activity.Timing(DateTime.UtcNow);
   string chosen=App.ClientArgument;
   if(File.Exists(preferences)){try{var p=new JavaScriptSerializer().Deserialize<Dictionary<string,string>>(File.ReadAllText(preferences));LoadTrayPreference(p);if(chosen.Length==0&&p.ContainsKey("client"))chosen=p["client"];if(p.ContainsKey("work"))SetupService.PackageRoot=p["work"];if(p.ContainsKey("autoUpdates"))AutoUpdates.IsChecked=p["autoUpdates"]!="false";if(p.ContainsKey("keepMaterialDownloads"))SetupService.KeepMaterialDownloads=p["keepMaterialDownloads"]!="false";}catch{}}
   WorkFolder.Text=SetupService.PackageRoot;
   KeepMaterialDownloads.IsChecked=SetupService.KeepMaterialDownloads;
   FullDownloadHint.Text="About "+(SetupService.MaterialArchives().Sum(part=>part.bytes)/1000000000.0).ToString("0.0")+" GB of artwork on a fresh install. Downloads can resume.";
   MemoryOption.Click+=(s,e)=>{memoryEdited=true;UpdateState();};
   LiteChoice.Checked+=Edition_Changed;FullChoice.Checked+=Edition_Changed;
   ready=true;App.Trace("Reading selected AO folder");if(chosen.Length>0&&App.UpdateTicket.Length==0)Choose(chosen,false);else UpdateState();App.Trace("AO folder ready");
   ShowPage(chosen.Length==0?"Installation":"Graphics");Filter();refreshTimer.Start();
   if(App.UpdateTicket.Length>0){FolderPath.Text=SidebarClient.Text="Restoring selected AO folder…";DetectedVersionsText.Text="Preparing the Horizon update…\nSelected AO folder: restoring from the update";}
   else if(store==null){var ignored=RefreshInstalled(true);}
   Closing+=(s,e)=>{if(appUpdateExit||App.RenderingPreview)return;if(busy){e.Cancel=true;MessageBox.Show(this,"Setup is still working. Keep Horizon open until it finishes so it can verify or recover the operation.","Setup in progress",MessageBoxButton.OK,MessageBoxImage.Information);}else if(!SaveChangesForClose()){e.Cancel=MessageBox.Show(this,"The last changes could not be saved. Close and discard only those unsaved changes?","Unsaved changes",MessageBoxButton.YesNo,MessageBoxImage.Question)!=MessageBoxResult.Yes;if(!e.Cancel)pending.Clear();}};
   StateChanged+=(s,e)=>HandleTrayWindowStateChanged();
   Closed+=(s,e)=>{saveTimer.Stop();refreshTimer.Stop();activityTimer.Stop();lifetime.Cancel();if(trayIcon!=null){trayIcon.Visible=false;trayIcon.Dispose();}if(trayImage!=null)trayImage.Dispose();};
   Loaded+=async(s,e)=>{if(App.RenderingPreview||App.LocalPreview)return;if(App.UpdateTicket.Length>0){await FinishDownloadedUpdate();return;}if(AutoUpdates.IsChecked==true){try{await Task.Delay(1500,lifetime.Token);await CheckForUpdates(false);}catch(OperationCanceledException){}}};
  }
  void AddNav(string title,string icon,string label=null){
   var line=new StackPanel{Orientation=Orientation.Horizontal};line.Children.Add(new TextBlock{Text=icon,FontFamily=new FontFamily("Segoe MDL2 Assets"),FontSize=15,Width=30,VerticalAlignment=VerticalAlignment.Center});line.Children.Add(new TextBlock{Text=label??title,FontSize=13});
   var button=new Button{Content=line,HorizontalContentAlignment=HorizontalAlignment.Left,Padding=new Thickness(12,11,12,11),Margin=new Thickness(0,0,0,7),BorderBrush=Brushes.Transparent,Background=Brushes.Transparent};button.Click+=(s,e)=>ShowPage(title);Navigation.Children.Add(button);nav.Add(title,button);
  }
  void StartSetupActivity(string message){activity.Start(message,DateTime.UtcNow);SetupActivityPanel.Visibility=Visibility.Visible;DismissSetupButton.IsEnabled=false;SetupProgress.Visibility=Visibility.Visible;ReportSetupActivity(message,-1);activityTimer.Start();}
  void ReportSetupActivity(string message,int percent){activity.Report(message,percent,DateTime.UtcNow);OperationText.Text=message;OperationTiming.Text=activity.Timing(DateTime.UtcNow);SetupProgress.IsIndeterminate=activity.Percent<0;if(activity.Percent>=0)SetupProgress.Value=activity.Percent;if(trayIcon!=null){string label="Rubi-Ka Horizon: "+message.Replace('\r',' ').Replace('\n',' ');trayIcon.Text=label.Substring(0,Math.Min(63,label.Length));}}
  void StopSetupActivity(){activity.Stop(DateTime.UtcNow);activityTimer.Stop();OperationTiming.Text=activity.Timing(DateTime.UtcNow);DismissSetupButton.IsEnabled=true;SetupProgress.IsIndeterminate=false;SetupProgress.Visibility=Visibility.Collapsed;}
  void DismissSetup_Click(object s,RoutedEventArgs e){if(!busy)SetupActivityPanel.Visibility=Visibility.Collapsed;}
  void OpenSetupLog_Click(object s,RoutedEventArgs e){try{string path=Path.Combine(App.StateRoot,"last-setup.log");if(File.Exists(path))Process.Start(new ProcessStartInfo(path){UseShellExecute=true});else OpenData_Click(s,e);}catch(Exception ex){MessageBox.Show(this,ex.Message,"Setup log",MessageBoxButton.OK,MessageBoxImage.Information);}}
  internal bool TrayVisible{get{return trayIcon!=null&&trayIcon.Visible;}}
  internal void RestoreFromTray(){var restore=trayRestoreState;Show();WindowState=restore;if(trayIcon!=null)trayIcon.Visible=false;if(!App.RenderingPreview)Activate();}
  void HideInTray(){
   if(!MinimizeToTrayEnabled)return;
   try{
    if(trayIcon==null){
     trayImage=System.Drawing.Icon.ExtractAssociatedIcon(SetupService.ExePath)??(System.Drawing.Icon)System.Drawing.SystemIcons.Application.Clone();
     trayIcon=new System.Windows.Forms.NotifyIcon{Icon=trayImage,Text="Rubi-Ka Horizon"};
     var menu=new System.Windows.Forms.ContextMenuStrip();menu.Items.Add("Open Horizon",null,(s,e)=>Dispatcher.BeginInvoke(new Action(RestoreFromTray)));trayLaunch=menu.Items.Add("Launch Anarchy Online",null,(s,e)=>Dispatcher.BeginInvoke(new Action(()=>Launch_Click(null,null))));menu.Items.Add("Open setup log",null,(s,e)=>Dispatcher.BeginInvoke(new Action(()=>OpenSetupLog_Click(null,null))));menu.Items.Add(new System.Windows.Forms.ToolStripSeparator());menu.Items.Add("Exit Horizon",null,(s,e)=>Dispatcher.BeginInvoke(new Action(()=>{RestoreFromTray();Close();})));trayIcon.ContextMenuStrip=menu;UpdateState();
     trayIcon.MouseClick+=(s,e)=>{if(e.Button==System.Windows.Forms.MouseButtons.Left)Dispatcher.BeginInvoke(new Action(RestoreFromTray));};
    }
    trayIcon.Visible=true;Hide();
   }catch(Exception ex){App.Trace("Tray icon unavailable; using taskbar minimization: "+ex.Message);}
  }
  internal void PreviewSetupActivity(){var now=DateTime.UtcNow;StartSetupActivity("Restoring previous installation: 14,345 / 58,475");activity.Start("Restoring previous installation: 0 / 58,475",now.AddSeconds(-85));activity.Report(OperationText.Text,24,now.AddSeconds(-12));SetupProgress.IsIndeterminate=false;SetupProgress.Value=activity.Percent;OperationTiming.Text=activity.Timing(now);}
  void ShowPage(string page){
   currentPage=page;RefreshNotice();
   GraphicsPage.Visibility=page=="Graphics"?Visibility.Visible:Visibility.Collapsed;
   DisplayPage.Visibility=page=="Display"?Visibility.Visible:Visibility.Collapsed;
   InstallationPage.Visibility=page=="Installation"?Visibility.Visible:Visibility.Collapsed;
   AboutPage.Visibility=page=="About"?Visibility.Visible:Visibility.Collapsed;
   UpdatesPage.Visibility=page=="Updates"?Visibility.Visible:Visibility.Collapsed;ReportPage.Visibility=page=="Report issue"?Visibility.Visible:Visibility.Collapsed;
   PatchNotesPage.Visibility=page=="Patch notes"?Visibility.Visible:Visibility.Collapsed;SuggestionsPage.Visibility=page=="Suggestions"?Visibility.Visible:Visibility.Collapsed;
   foreach(var b in nav)b.Value.Background=b.Key==page?new SolidColorBrush(Color.FromRgb(37,58,65)):Brushes.Transparent;
   PageTitle.Text=page=="Display"?"Display Settings":page;
   if(page=="Display")RefreshGraphicsCards();
   PageSubtitle.Text=page=="Display"?"Choose your screen and graphics card.":page=="Graphics"?"Make Rubi-Ka your own. Changes save automatically.":page=="Installation"?"Set up Horizon in two steps.":page=="Updates"?"The latest improvements, in one place.":page=="Patch notes"?"What's new in Horizon.":page=="Suggestions"?"Help shape the next version.":page=="Report issue"?"Tell us what went wrong.":"Explore what Horizon adds to Anarchy Online.";
  }
  public void PreviewPage(string page){if(nav.ContainsKey(page))ShowPage(page);}
  public void PreviewBusy(){busy=true;UpdateState();Status("Checking installed files…","Full HD repair verifies the artwork. This can take several minutes.");}
  public void PreviewReport(){if(App.RenderingPreview){IssueDescription.Text="Example diagnostic report";PrepareReport_Click(null,null);}}
  public async Task PreviewInstalled(){while(detecting)await Task.Delay(20);await RefreshInstalled(true);}
  async Task RefreshInstalled(bool force){
   if(force)while(detecting)await Task.Delay(20);if(busy||detecting)return;string target=client,edition=FullChoice.IsChecked==true?"full":"lite",key=InstallDetection.Key(target,edition);if(!force&&key==detectedKey)return;
   detecting=true;try{var info=await Task.Run(()=>InstallDetection.Read(target,edition));if(target!=client||edition!=(FullChoice.IsChecked==true?"full":"lite"))return;detected=info;detectedKey=key;
    string graphics=!info.GraphicsPresent?"Not installed":info.GraphicsVersion+(info.Edition=="full"?" · Full HD":info.Edition=="lite"?" · Lite":" · edition unknown");
    GraphicsInstallStatus.Text=info.GraphicsPresent?(info.Edition=="full"?"Full HD installed":info.Edition=="lite"?"Lite installed":"RKH graphics detected"):"Ready to install";GraphicsInstallDetail.Text=info.GraphicsPresent?(info.GraphicsCurrent?"You're ready to play.":"You can update this installation below."):"Choose your artwork below to get started.";
    AppInstallStatus.Text=info.AppPresent?"Installed app: "+info.AppVersion+(info.AppManaged?"":" (unverified)"):"Horizon is running as a portable copy; the app is not installed in the Start menu.";
    if(!memoryEdited&&info.GraphicsManaged&&info.MemoryEnabled.HasValue)MemoryOption.IsChecked=info.MemoryEnabled.Value;
    if(info.Warning.Length>0)AppInstallStatus.Text+="\n"+info.Warning;
    AppInstallButton.Content=info.AppPresent?(info.AppCurrent?"Start-menu app is installed":"Update Start-menu app"):"Install app only (Start menu)";AppInstallButton.IsEnabled=!info.AppCurrent;
    DetectedVersionsText.Text="Installed Horizon app: "+info.AppVersion+"\nSelected AO graphics: "+(target.Length==0?"No AO folder selected":graphics);
    if(availableUpdate!=null&&UpdateService.Compare(availableUpdate.Tag,UpdateService.VersionTag)<=0&&info.AppCurrent&&(!info.GraphicsPresent||info.GraphicsCurrent))SetUpdateNotice(false,"");
    if(graphicsUpdate&&info.AppCurrent){
     if(!info.GraphicsPresent||info.GraphicsCurrent){graphicsUpdate=false;ApplyUpdateButton.Visibility=Visibility.Collapsed;UpdateMessage.Text=info.GraphicsPresent?"Horizon app and selected graphics are up to date.":"Horizon app is installed and up to date.";}
     else ApplyUpdateButton.Content="Update graphics";
    }
   }catch(Exception ex){GraphicsInstallDetail.Text="Could not read installation details: "+ex.Message;}
   finally{detecting=false;UpdateState();}
  }
  void Choose(string folder,bool save){
   if(!SavePending())return;
   try{
    var next=new SettingsStore(folder,catalog.settings);client=next.DirectoryPath;store=next;pending.Clear();activeLook=looks?.Selected(client);
    graphicsUpdate=false;if(!sendingReport)ResetReport(false);detected=null;detectedKey="";memoryEdited=false;
    if(save)SavePreferences();
    FolderPath.Text=client;SidebarClient.Text=client;
    RefreshSettings(true);RefreshDisplayPreferences();LoadPresetSelection();Status("Settings ready.","Saved changes are picked up by AO, usually within half a second.");
    ReadSelectedEdition();
   }catch(Exception ex){Status("Could not open this AO installation.",ex.Message);}
   UpdateState();var ignored=RefreshInstalled(true);
  }
  void ReadSelectedEdition(){
   LiteChoice.IsChecked=false;FullChoice.IsChecked=false;
   var receipt=Path.Combine(client,"ao-vk-live.install.json");if(File.Exists(receipt)){try{var m=new JavaScriptSerializer{MaxJsonLength=32000000}.Deserialize<Dictionary<string,object>>(File.ReadAllText(receipt));if(m.ContainsKey("edition")){FullChoice.IsChecked=(string)m["edition"]=="full";LiteChoice.IsChecked=(string)m["edition"]=="lite";}}catch{}}
  }
  bool RestoreSelectedClientSettings(){
   if(store!=null)return true;
   if(client.Length==0){Status("Choose an AO folder first.","Use Choose folder on the Installation page.");return false;}
   try{store=new SettingsStore(client,catalog.settings);}
   catch(Exception ex){Status("Could not open the selected AO installation.",ex.Message);return false;}
   client=store.DirectoryPath;FolderPath.Text=SidebarClient.Text=client;activeLook=looks?.Selected(client);
   RefreshSettings(true);RefreshDisplayPreferences();RefreshPresetChoices();ReadSelectedEdition();
   UpdateState();
   return true;
  }
  void UpdateState(){
   UpdateDisplayState();
   bool has=store!=null,installed=has&&File.Exists(Path.Combine(client,"ao-vk.dll"));
   SettingsList.IsEnabled=installed&&!busy;PresetControls.IsEnabled=installed&&!busy;InstallationPage.IsEnabled=!busy;LaunchButton.IsEnabled=has&&!busy;InstallButton.IsEnabled=has&&!busy;
   InstallButton.Content=detected==null?"Checking installation…":MemoryChanged&&detected.GraphicsCurrent&&detected.AppCurrent?"Apply memory setting":detected.PrimaryAction;InstallButton.IsEnabled=has&&!busy&&detected!=null&&(!(detected.AppCurrent&&detected.GraphicsCurrent)||MemoryChanged);
   if(LiteChoice.IsChecked!=true&&FullChoice.IsChecked!=true){InstallButton.Content="Choose Lite or Full HD above";InstallButton.IsEnabled=false;}
   RemoveFullHdButton.IsEnabled=!busy&&detected!=null&&detected.Edition=="full";
   UndoButton.IsEnabled=store!=null&&store.CanUndo&&!busy;
   CheckUpdatesButton.IsEnabled=!busy&&!checkingUpdate&&!downloadingUpdate;ApplyUpdateButton.IsEnabled=!busy&&!checkingUpdate&&!downloadingUpdate;
   if(trayLaunch!=null)trayLaunch.Enabled=has&&!busy&&File.Exists(Path.Combine(client,"Anarchy.exe"));
   if(has&&!installed&&!busy)SaveDetail.Text="Install graphics from the Installation page to use live settings.";
  }
  async void Edition_Changed(object sender,RoutedEventArgs e){if(!ready||busy)return;UpdateState();await RefreshInstalled(true);}
  void RefreshSettings(bool force){
   if(store==null)return;
   try{var values=store.Read();foreach(var setting in catalog.settings){if(pending.ContainsKey(setting.key))continue;string v;double n=setting.defaultValue;if(values.TryGetValue(setting.key,out v)){try{n=setting.Normalize(setting.Parse(v));}catch{}}
     if(force||Math.Abs(setting.Value-n)>.000001)setting.Value=n;
    }RefreshExperience();}catch(Exception ex){if(force)Status("Could not read graphics settings.",ex.Message);}
  }
  public void Change(Setting setting,double value){
   if(store==null||busy)return;
   try{value=setting.Normalize(value);setting.Value=value;pending[setting.key]=value;if(setting.key=="RVK_TerraBlend"){var legacy=catalog.settings.FirstOrDefault(s=>s.key=="RVK_GroundOn");if(legacy!=null){legacy.Value=0;pending[legacy.key]=0;}}Status("Saving your changes…","Only this AO installation will change.");saveTimer.Stop();saveTimer.Start();}
   catch(Exception ex){Status("Check this setting.",ex.Message);}
  }
  bool SavePending(){
   if(pending.Count==0||store==null)return true;
   try{store.Save(pending);presets?.RecordEdits(client,pending);int count=pending.Count;pending.Clear();RefreshPresetReview();Status(count==1?"Setting saved.":count+" settings saved.","AO reads saved changes automatically, including while it's in the background.");UpdateState();return true;}
   catch(Exception ex){Status("The change could not be saved.",ex.Message+" Your other settings are preserved.");return false;}
  }
  internal bool SaveChangesForClose(){return appUpdateExit||SavePending();}
  public void Status(string title,string detail){SaveStatus.Text=title;SaveDetail.Text=detail;}
  void Filter(){if(!ready||catalog==null)return;string text=Search.Text.Trim(),section=SectionFilter.SelectedItem as string??"All settings";
   bool keybinds=section=="Keybinds";KeybindsView.Visibility=keybinds?Visibility.Visible:Visibility.Collapsed;SettingsList.Visibility=keybinds?Visibility.Collapsed:Visibility.Visible;PresetControls.Visibility=keybinds||focusSettings?Visibility.Collapsed:Visibility.Visible;NoSettingsMessage.Visibility=Visibility.Collapsed;
   if(keybinds){var rows=KeybindHelp.All.Where(x=>text.Length==0||x.SearchText.IndexOf(text,StringComparison.OrdinalIgnoreCase)>=0).ToList();var view=new System.Windows.Data.ListCollectionView(rows);view.GroupDescriptions.Add(new System.Windows.Data.PropertyGroupDescription("Group"));KeybindsList.ItemsSource=view;return;}
   var options=optionRows;
   var result=options.Where(x=>(section=="Look & atmosphere"?StyleProfiles.Includes(x):section=="New options"?x.NeedsReview:section=="Common settings"?x.Quick||x.NeedsReview:section=="All settings"||x.Category==section)&&
    (text.Length==0||(x.Title+" "+x.label+" "+x.Category+" "+x.key).IndexOf(text,StringComparison.OrdinalIgnoreCase)>=0)).ToList();
   // Searching always reaches every setting, independent of the recommended list.
   if(text.Length>0&&section=="Common settings")result=options.Where(x=>(x.Title+" "+x.label+" "+x.Category+" "+x.key).IndexOf(text,StringComparison.OrdinalIgnoreCase)>=0).ToList();
   catalog.UpdateOptionGuides(result);
   var settingsView=new System.Windows.Data.ListCollectionView(result);
   settingsView.GroupDescriptions.Add(new System.Windows.Data.PropertyGroupDescription("Category"));
   SettingsList.ItemsSource=settingsView;
   NoSettingsMessage.Visibility=result.Count==0?Visibility.Visible:Visibility.Collapsed;
  }
  void ResetSettingsScroll(){if(!ready)return;SettingsList.ApplyTemplate();(SettingsList.Template.FindName("SettingsScroll",SettingsList) as ScrollViewer)?.ScrollToTop();}
  void Filter_Changed(object sender,TextChangedEventArgs e){Filter();ResetSettingsScroll();}void Section_Changed(object sender,SelectionChangedEventArgs e){if(!ReferenceEquals(e.Source,SectionFilter))return;Filter();ResetSettingsScroll();if(ready&&SectionFilter.SelectedItem!=null)SectionFilter.ScrollIntoView(SectionFilter.SelectedItem);}
  void Keybinds_Click(object sender,RoutedEventArgs e){Search.Text="";SectionFilter.SelectedItem="Keybinds";}
  internal void PreviewKeybinds(){ShowPage("Graphics");Keybinds_Click(null,null);}
  void Graphics_Click(object s,RoutedEventArgs e){ShowPage("Graphics");}void Installation_Click(object s,RoutedEventArgs e){ShowPage("Installation");}
  void Browse_Click(object s,RoutedEventArgs e){if(busy)return;using(var dialog=new System.Windows.Forms.FolderBrowserDialog{Description="Choose the classic Anarchy Online folder",SelectedPath=client,ShowNewFolderButton=false})if(dialog.ShowDialog()==System.Windows.Forms.DialogResult.OK)Choose(dialog.SelectedPath,true);}
  void Refresh_Click(object s,RoutedEventArgs e){if(store==null||busy)return;if(SavePending()){RefreshSettings(true);Status("Settings refreshed.","Changes made in the game are shown here too.");}}
  void Preset_Click(object s,RoutedEventArgs e){ApplySelectedPreset();}
  void Undo_Click(object s,RoutedEventArgs e){if(store==null||busy||!SavePending())return;try{store.Undo();RefreshSettings(true);if(presets?.ActiveCustom(client)!=null)presets.RecordEdits(client,catalog.settings.Where(x=>!x.NeedsReview).ToDictionary(x=>x.key,x=>x.Value));RefreshPresetReview();Status("Previous settings restored.","AO will pick up the restored values automatically.");UpdateState();}catch(Exception ex){Status("Undo paused to preserve newer settings.",ex.Message);}}
  internal async Task Operation(string action,string existingEdition=null){
   if(busy||!RestoreSelectedClientSettings()||!SavePending())return;
   if((action=="Install"||action=="Update"||action=="Repair")&&LiteChoice.IsChecked!=true&&FullChoice.IsChecked!=true){ShowPage("Installation");Status("Choose Lite or Full HD first.","Lite keeps most original textures. Full HD installs extra artwork.");return;}
   try{ClientClosedCheck(client);}catch(Exception ex){Status("Close this AO client before setup.",ex.Message);return;}
   if((action=="Uninstall"||action=="Reset settings")&&!ConfirmMaintenance(action=="Uninstall"?"Remove the graphics add-on from this AO folder? Personal files and preferences are kept.":"Reset graphics preferences to their defaults? The current settings file is backed up first. Close AO and its launcher before continuing.",action=="Uninstall"?"Remove graphics":"Reset settings"))return;
   busy=true;ShowPage("Installation");StartSetupActivity("Checking saved setup files before "+action.ToLowerInvariant()+"…");UpdateState();
   OperationText.Text=action=="Uninstall"?"Preparing to remove graphics…":action=="Repair"?"Checking the installed graphics files and artwork. This can take several minutes.":"Preparing setup…";
   Status(action=="Uninstall"?"Removal in progress…":action=="Repair"?"Repair in progress…":"Setup in progress…","Settings are temporarily locked while setup checks this installation.");
   try{
    SavePreferences();
    if((action=="Install"||action=="Update")&&!App.LocalPreview&&!SetupService.AppInstalled){OperationText.Text="Installing the Horizon application…";await Task.Run(AppInstaller);}
    await GraphicsSetupRunner(action,client,existingEdition??(FullChoice.IsChecked==true?"full":"lite"),(message,percent)=>Dispatcher.BeginInvoke(new Action(()=>ReportSetupActivity(message,percent))),MemoryOption.IsChecked!=true);
    int missing=action=="Reset settings"||action=="Uninstall"?0:await Task.Run(()=>UpdateService.MissingOptionalArtwork(client));
    OperationText.Text=action=="Uninstall"?"Graphics removed. Your preferences and personal files were preserved.":action=="Reset settings"?"Settings reset. Defaults will be created when AO starts again.":missing>0?"Graphics are ready to play. Use Repair files to retry "+missing+" optional HD artwork files.":"Installation finished. You can launch AO from the sidebar.";
    if(action=="Reset settings")store=new SettingsStore(client,catalog.settings);RefreshSettings(true);Status("Finished.",OperationText.Text);
   }catch(Exception ex){OperationText.Text=ex.Message;StopSetupActivity();Status("Setup did not finish.","See the setup log for details.");OfferSetupReport(action,ex.Message);}
   finally{StopSetupActivity();busy=false;memoryEdited=false;await RefreshInstalled(true);UpdateState();}
  }
  async void Install_Click(object s,RoutedEventArgs e){await RefreshInstalled(true);if(detected!=null&&detected.GraphicsCurrent&&!MemoryChanged){await InstallAppOnly();return;}await Operation(File.Exists(Path.Combine(client,"ao-vk-live.install.json"))?"Update":"Install");await RefreshInstalled(true);}
  async void RemoveFullHd_Click(object s,RoutedEventArgs e){
   if(busy||detected==null||detected.Edition!="full")return;
   if(MessageBox.Show(this,"Remove the Full HD artwork and keep the Lite graphics engine, Horizon app and your settings? Close AO and its launcher first.","Remove Full HD",MessageBoxButton.OKCancel,MessageBoxImage.Question)!=MessageBoxResult.OK)return;
   LiteChoice.IsChecked=true;await Operation("Update");
  }
  async void Repair_Click(object s,RoutedEventArgs e){await Operation("Repair");}async void Reset_Click(object s,RoutedEventArgs e){await Operation("Reset settings");}async void Uninstall_Click(object s,RoutedEventArgs e){await Operation("Uninstall");}
  async void InstallApp_Click(object s,RoutedEventArgs e){await InstallAppOnly();}
  async Task InstallAppOnly(){if(busy)return;busy=true;UpdateState();try{SavePreferences();var target=await Task.Run(AppInstaller);Status("Horizon installed in your Start menu.",target);}catch(Exception ex){Status("The app could not be installed.",ex.Message);OfferSetupReport("Install Horizon app",ex.Message);}finally{busy=false;await RefreshInstalled(true);UpdateState();}}
  void Launch_Click(object s,RoutedEventArgs e){if(store==null||busy)return;if(!SavePending()){RestoreFromTray();return;}try{Process.Start(new ProcessStartInfo(Path.Combine(client,"Anarchy.exe")){WorkingDirectory=client,UseShellExecute=true});}catch(Exception ex){RestoreFromTray();Status("AO could not be launched.",ex.Message);}}
  void OpenData_Click(object s,RoutedEventArgs e){Process.Start(new ProcessStartInfo("explorer.exe","\""+App.StateRoot+"\""){UseShellExecute=true});}
  void SavePreferences(){File.WriteAllText(preferences,new JavaScriptSerializer().Serialize(new Dictionary<string,string>{{"client",client},{"work",SetupService.PackageRoot},{"autoUpdates",AutoUpdates.IsChecked==true?"true":"false"},{"minimizeToTray",MinimizeToTrayEnabled?"true":"false"},{"keepMaterialDownloads",SetupService.KeepMaterialDownloads?"true":"false"}}));}
  void KeepMaterialDownloads_Click(object sender,RoutedEventArgs e){SetupService.KeepMaterialDownloads=KeepMaterialDownloads.IsChecked==true;SavePreferences();}
  async void ClearMaterialDownloads_Click(object sender,RoutedEventArgs e){
   if(busy||MessageBox.Show(this,"Remove verified Full HD ZIPs from this download folder? Repair and additional installs may download them again.","Clear saved HD downloads",MessageBoxButton.YesNo,MessageBoxImage.Question)!=MessageBoxResult.Yes)return;
   busy=true;UpdateState();
   try{long bytes=await Task.Run(()=>SetupService.ClearMaterialDownloads(SetupService.PackageRoot,(message,percent)=>Dispatcher.BeginInvoke(new Action(()=>Status(message,"Checking the saved downloads")))));Status(bytes==0?"No verified saved HD downloads found.":"Freed "+(bytes/1000000000.0).ToString("0.##")+" GB of saved HD downloads.","Installed artwork stays available.");}
   catch(Exception ex){Status("Saved downloads could not be cleared.",ex.Message);}
   finally{busy=false;UpdateState();}
  }
  void AutoUpdates_Click(object s,RoutedEventArgs e){try{SavePreferences();}catch(Exception ex){Status("Could not save the update preference.",ex.Message);}}
  async void CheckUpdates_Click(object s,RoutedEventArgs e){await CheckForUpdates(true);}
  async Task CheckForUpdates(bool manual){
   if(busy||checkingUpdate||downloadingUpdate)return;checkingUpdate=true;if(manual)ShowPage("Updates");UpdateMessage.Text="Checking GitHub for updates…";UpdateDetail.Text="";UpdateState();
   try{
    await RefreshInstalled(true);string selected=client,edition=FullChoice.IsChecked==true?"full":"lite";var release=await ReleaseChecker(lifetime.Token);
    bool newer=UpdateService.Compare(release.Tag,UpdateService.VersionTag)>0;
    if(availableUpdate==null||availableUpdate.Tag!=release.Tag||availableUpdate.Sha256!=release.Sha256)downloadedUpdate="";availableUpdate=release;
    bool needsGraphics=selected==client&&detected!=null&&detected.GraphicsPresent&&!detected.GraphicsCurrent,needsApp=detected!=null&&!detected.AppCurrent;
    graphicsUpdate=!newer&&(needsGraphics||needsApp);
    ApplyUpdateButton.Visibility=newer||graphicsUpdate?Visibility.Visible:Visibility.Collapsed;ApplyUpdateButton.Content=newer?"Update to latest":needsGraphics?(needsApp?"Update app + graphics":"Update graphics"):detected!=null&&detected.AppPresent?"Update installed app":"Install Horizon app";
    UpdateMessage.Text=newer?"Horizon "+release.Tag.TrimStart('v')+" is ready to install.":needsGraphics?"An update is ready for your game.":needsApp?"Your Start-menu copy needs updating.":"You're up to date.";
    UpdateDetail.Text=newer?"Includes the latest app and game improvements. Your settings are kept.":needsGraphics?"Close AO, then choose Update graphics.":"";
    SetUpdateNotice(newer||needsGraphics||(needsApp&&detected!=null&&detected.AppPresent),newer?"Horizon "+release.Tag.TrimStart('v')+" is available.":needsGraphics?"An update is available for your selected AO graphics.":"An update is available for the installed Horizon app.");
    if(!manual&&(newer||needsGraphics))Status("A Horizon update is available.","Use View updates above to open the Updates page. Your game continues running.");
   }catch(OperationCanceledException){if(!lifetime.IsCancellationRequested)ShowUpdateCheckFailure("The update check timed out. Try again when the connection is available.");}
   catch(Exception ex){ShowUpdateCheckFailure(ex.Message);}
   finally{checkingUpdate=false;UpdateState();}
  }
  void ShowUpdateCheckFailure(string detail){
   bool knownNewer=availableUpdate!=null&&UpdateService.Compare(availableUpdate.Tag,UpdateService.VersionTag)>0;
   bool local=!knownNewer&&detected!=null&&(!detected.AppCurrent||(detected.GraphicsPresent&&!detected.GraphicsCurrent));
   if(local){graphicsUpdate=true;ApplyUpdateButton.Visibility=Visibility.Visible;ApplyUpdateButton.Content=detected.GraphicsPresent&&!detected.GraphicsCurrent?"Update graphics":"Update installed app";}
   UpdateMessage.Text=local?"Online check unavailable. The bundled update is still available.":"Could not check for updates.";
   UpdateDetail.Text=detail+(local?" Use the update button to apply the verified files already bundled with this Horizon app.":"");
  }
  async void ApplyUpdate_Click(object s,RoutedEventArgs e){
   await ApplyLatestUpdate();
  }
  internal async Task ApplyLatestUpdate(){
   if(busy||checkingUpdate||downloadingUpdate)return;
   downloadingUpdate=true;UpdateState();UpdateProgress.Visibility=Visibility.Visible;UpdateMessage.Text="Checking the newest Horizon release…";
   try{
    // A graphics-only retry applies this executable's pinned package. It does
    // not need release discovery or a new app download, even when GitHub is down.
    if(graphicsUpdate&&(availableUpdate==null||UpdateService.Compare(availableUpdate.Tag,UpdateService.VersionTag)<=0)){
     UpdateMessage.Text="Applying the bundled update…";await ApplyBundledUpdate();return;
    }
    var prepared=await UpdateService.DownloadLatest(ReleaseChecker,async(release,cancel)=>{
     UpdateMessage.Text="Downloading Horizon "+release.Tag.TrimStart('v')+"…";long last=0;
     return await ReleaseDownloader(release,(done,total)=>{long now=Environment.TickCount;if(done!=total&&now-last<100)return;last=now;Dispatcher.BeginInvoke(new Action(()=>{UpdateProgress.Value=100.0*done/total;UpdateDetail.Text=(done/1000000.0).ToString("0.0")+" / "+(total/1000000.0).ToString("0.0")+" MB";}));},cancel);
    },lifetime.Token);
    availableUpdate=prepared.Release;downloadedUpdate=prepared.File;
    if(downloadedUpdate.Length>0){UpdateMessage.Text="Applying the newest verified Horizon update…";await ApplyDownloadedAppUpdate();}
    else if(graphicsUpdate)await ApplyBundledUpdate();
    else{ApplyUpdateButton.Visibility=Visibility.Collapsed;SetUpdateNotice(false,"");UpdateMessage.Text="Horizon is up to date.";}
   }
   catch(OperationCanceledException){if(!lifetime.IsCancellationRequested){UpdateMessage.Text="The update timed out.";UpdateDetail.Text="Try again. Nothing was installed.";}}
   catch(Exception ex){UpdateMessage.Text="Update was not installed.";UpdateDetail.Text=ex.Message;}
   finally{downloadingUpdate=false;UpdateProgress.Visibility=Visibility.Collapsed;UpdateState();}
  }
  async Task ApplyBundledUpdate(){
   string selected=client;await RefreshInstalled(true);
   if(client!=selected)throw new IOException("The selected AO folder changed. Choose the update again for that folder.");
   if(detected!=null&&!detected.AppCurrent)await InstallAppOnly();
   if(detected!=null&&detected.GraphicsPresent&&!detected.GraphicsCurrent){
    string edition=UpdateService.InstalledGraphicsEdition(client);
    if(edition.Length==0)throw new IOException("The existing graphics changed or could not be verified. Use Installation to review this folder.");
    bool wasBusy=busy;busy=true;try{FullChoice.IsChecked=edition=="full";LiteChoice.IsChecked=edition=="lite";}finally{busy=wasBusy;}
    await Operation("Update existing",edition);
   }
   await RefreshInstalled(true);
   UpdateMessage.Text=detected!=null&&detected.GraphicsPresent&&!detected.GraphicsCurrent?"Graphics still need updating. See the setup status for details.":"The bundled update is complete.";
  }
  internal Task ApplyDownloadedAppUpdate(){
   if(downloadedUpdate.Length==0||availableUpdate==null)return Task.CompletedTask;
   if(pending.Count>0){UpdateMessage.Text="Wait for your graphics changes to finish saving, then apply the app update.";return Task.CompletedTask;}
   try{
    saveTimer.Stop();SavePreferences();
    string ticket=UpdateService.PrepareHandoff(downloadedUpdate,availableUpdate,client,FullChoice.IsChecked==true?"full":"lite",MemoryOption.IsChecked!=true);
    appUpdateExit=true;
    UpdatedProcessStarter(downloadedUpdate,"--finish-update \""+ticket+"\" --state-root \""+App.StateRoot+"\"");
    UpdateWindowCloser();
   }catch(Exception ex){appUpdateExit=false;UpdateMessage.Text="Could not apply the app update.";UpdateDetail.Text=ex.Message;}
   return Task.CompletedTask;
  }
  internal async Task FinishDownloadedUpdate(){
   ShowPage("Updates");busy=true;StartSetupActivity("Applying the verified Horizon update…");UpdateState();UpdateProgress.Visibility=Visibility.Visible;UpdateProgress.IsIndeterminate=true;UpdateMessage.Text="Applying the verified Horizon update…";
   try{
    var ticket=await Task.Run(()=>UpdateService.ReadHandoff(App.UpdateTicket));await CompleteAppUpdate(ticket);
   }catch(Exception ex){ReportSetupActivity(ex.Message,-1);UpdateMessage.Text="The app update could not finish.";UpdateDetail.Text=ex.Message;App.Trace("Update failed: "+ex.Message);OfferSetupReport("Update Horizon",ex.Message);}
   finally{
    StopSetupActivity();
    // The update receiver can remain open when its restart or graphics update fails.
    if(!appUpdateExit&&client.Length>0)RestoreSelectedClientSettings();
    busy=false;UpdateProgress.IsIndeterminate=false;UpdateProgress.Visibility=Visibility.Collapsed;UpdateState();
   }
   if(!appUpdateExit&&client.Length>0)await RefreshInstalled(true);
  }
  internal async Task CompleteAppUpdate(Dictionary<string,object> ticket){
   object scope;string intent=ticket.TryGetValue("updateScope",out scope)?scope as string:"app-and-existing-graphics";
   if(intent!="app"&&intent!="app-and-existing-graphics")throw new IOException("Unsupported app update action.");
   string target=ticket.ContainsKey("client")?ticket["client"] as string:"";if(target==null)throw new IOException("Invalid update folder reference.");
   // Display the validated handoff immediately, without opening settings or
   // running migrations while the old installation is being replaced.
   client=target;detected=null;detectedKey="";
   FolderPath.Text=SidebarClient.Text=target.Length>0?target:"No AO folder selected";
   DetectedVersionsText.Text="Updating the installed Horizon app…\nSelected AO folder: "+(target.Length>0?target:"None selected");
   saveTimer.Stop();string installed=await Task.Run(AppInstaller);
   client=target;SavePreferences();string outcome="Graphics are not installed; no textures were downloaded.";
   try{
    string edition=intent=="app-and-existing-graphics"?UpdateService.InstalledGraphicsEdition(target):"";
    if(edition.Length>0){
     outcome="Your installed graphics already match this update.";
     if(!UpdateService.GraphicsCurrent(target,edition)){
      ClientClosedCheck(target);
      if(UpdateService.InstalledGraphicsEdition(target)==edition){
       bool skipMemory=ticket.ContainsKey("skipMemoryChange")&&Convert.ToBoolean(ticket["skipMemoryChange"]);
       await GraphicsSetupRunner("Update existing",target,edition,(message,percent)=>Dispatcher.BeginInvoke(new Action(()=>ReportSetupActivity(message,percent))),skipMemory);
       int missing=await Task.Run(()=>UpdateService.MissingOptionalArtwork(target));
       outcome=missing>0?"Graphics are ready to play. Use Repair files to retry "+missing+" optional HD artwork files.":"Your installed "+(edition=="full"?"Full HD":"Lite")+" graphics were updated too.";
      }else outcome="Graphics were removed or changed; they were left untouched.";
     }
    }else if(target.Length>0&&File.Exists(Path.Combine(target,"ao-vk.dll")))outcome="Existing graphics could not be verified. Use Installation to check them; they were left untouched.";
   }catch(Exception ex){throw new IOException("Horizon was updated, but its graphics update could not finish. "+ex.Message+" Use Updates to retry after closing the selected game and launcher.",ex);}
   SetUpdateNotice(false,"");UpdateMessage.Text="Horizon updated.";UpdateDetail.Text=outcome;
   string args;using(var parent=Process.GetCurrentProcess())args="--state-root \""+App.StateRoot+"\" --app-update-complete --wait-horizon-parent "+parent.Id+" "+parent.StartTime.ToUniversalTime().Ticks;
   if(target.Length>0)args+=" --client \""+target+"\"";
   appUpdateExit=true;try{UpdatedProcessStarter(installed,args);busy=false;UpdateWindowCloser();}catch{appUpdateExit=false;throw;}
  }
  void OfferSetupReport(string action,string error){
   string details=error.Length>1400?error.Substring(0,1400)+"…":error;
   if(sendingReport){MessageBox.Show(this,details,"Horizon setup",MessageBoxButton.OK,MessageBoxImage.Information);return;}
   if(!ConfirmSetupReport(details+"\n\nWould you like to review an issue report? You can choose whether to include logs before sending."))return;
   ResetReport(reportAccepted);
   reportSetupClient=client;
   reportSetupGpuLog=IssueReports.SetupGpuLog(error);
   if(string.IsNullOrWhiteSpace(IssueTitle.Text)||IssueTitle.Text=="Horizon issue")IssueTitle.Text="Horizon setup failed";
   string summary="Setup action: "+action+"\n\n"+IssueReports.Scrub(details,client);
   string draft=IssueDescription.Text.Trim();
   IssueDescription.Text=(draft.Length==0?summary:draft+"\n\n"+summary);
   ShowPage("Report issue");
   PrepareReport_Click(null,null);
  }
  void PrepareReport_Click(object s,RoutedEventArgs e){
   if(sendingReport||reportAccepted)return;SetReportAccepted(false);try{preparedReport=IssueReports.Prepare(reportSetupClient??client,IssueTitle.Text,IssueDescription.Text,IncludeLogs.IsChecked==true,reportSetupGpuLog);ReportPreview.Text=preparedReport.Body;ReportReviewBlock.Visibility=Visibility.Visible;SendReportButton.IsEnabled=true;OpenReportButton.IsEnabled=true;ReportMessage.Text="Review the report below. Send report emails these excerpts to dev@asyncstuff.com through asyncstuff.com. A ZIP is also saved locally.";}
   catch(Exception ex){ReportMessage.Text=ex.Message;preparedReport=null;ReportReviewBlock.Visibility=Visibility.Collapsed;SendReportButton.IsEnabled=false;OpenReportButton.IsEnabled=false;}
  }
  void SetReportAccepted(bool accepted){
   reportAccepted=accepted;SendReportButton.Content=accepted?"Send a New Report":"Send report";
   PrepareReportButton.IsEnabled=!accepted&&!sendingReport;IssueTitle.IsEnabled=IssueDescription.IsEnabled=IncludeLogs.IsEnabled=!accepted&&!sendingReport;
   ReportMessagePanel.Background=accepted?new SolidColorBrush(Color.FromRgb(65,30,36)):Brushes.Transparent;
   ReportMessage.Foreground=accepted?Brushes.LightCoral:new SolidColorBrush(Color.FromRgb(158,178,186));ReportMessage.FontWeight=accepted?FontWeights.Bold:FontWeights.Normal;
  }
  void ResetReport(bool clearFields){
   preparedReport=null;SetReportAccepted(false);SendReportButton.IsEnabled=OpenReportButton.IsEnabled=false;ReportPreview.Clear();ReportReviewBlock.Visibility=Visibility.Collapsed;ReportMessage.Text="";
   if(clearFields){reportSetupClient=null;reportSetupGpuLog=null;IssueTitle.Clear();IssueDescription.Clear();IncludeLogs.IsChecked=true;IssueTitle.Focus();}
  }
  async void SendReport_Click(object s,RoutedEventArgs e){
   if(sendingReport)return;if(reportAccepted){ResetReport(true);return;}if(preparedReport==null)return;
   if(preparedReport.Description!=IssueDescription.Text||preparedReport.RawTitle!=IssueTitle.Text||preparedReport.IncludesLogs!=(IncludeLogs.IsChecked==true)){ReportMessage.Text="Your report options changed. Prepare and review the report again before sending.";return;}
   sendingReport=true;SendReportButton.IsEnabled=false;SetReportAccepted(false);
   try{ReportMessage.Text="Sending the reviewed report…";string accepted=await ReportSender(preparedReport,lifetime.Token);ReportMessage.Text="✓ "+accepted+" Your report has been sent. Choose Send a New Report to clear this form and start again.";SetReportAccepted(true);}
   catch(OperationCanceledException){if(!lifetime.IsCancellationRequested)ReportMessage.Text="The confirmation timed out. You can retry this report; the service uses its ID to avoid duplicate mail.";}
   catch(Exception ex){ReportMessage.Text=ex.Message;}
   finally{sendingReport=false;SetReportAccepted(reportAccepted);SendReportButton.IsEnabled=true;}
  }
  void OpenReport_Click(object s,RoutedEventArgs e){if(preparedReport!=null)try{Process.Start(new ProcessStartInfo("explorer.exe","/select,\""+preparedReport.Archive+"\""){UseShellExecute=true});}catch(Exception ex){ReportMessage.Text=ex.Message;}}
  void WorkFolder_Click(object s,RoutedEventArgs e){if(busy)return;using(var dialog=new System.Windows.Forms.FolderBrowserDialog{Description="Choose a folder for resumable Full HD downloads and temporary setup files. Existing Preview 24 material ZIPs in this folder can be reused.",SelectedPath=SetupService.PackageRoot})if(dialog.ShowDialog()==System.Windows.Forms.DialogResult.OK){SetupService.PackageRoot=Path.GetFullPath(dialog.SelectedPath);WorkFolder.Text=SetupService.PackageRoot;SavePreferences();}}
  void Minimize_Click(object s,RoutedEventArgs e){WindowState=WindowState.Minimized;}void Maximize_Click(object s,RoutedEventArgs e){WindowState=WindowState==WindowState.Maximized?WindowState.Normal:WindowState.Maximized;}void Close_Click(object s,RoutedEventArgs e){Close();}
 }
}

using System;
using System.ComponentModel;
using System.Globalization;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace Horizon {
 public class SettingRow:UserControl {
  Setting setting;bool syncing;CheckBox toggle;ComboBox choice,levelChoice;Slider slider;TextBox number;TextBlock readout,title,review,valueLabel;Button confirm;OptionGuideLayer guides;System.Collections.Generic.List<Choice> friendlyLevels;
  public SettingRow(){Loaded+=(s,e)=>Bind();Unloaded+=(s,e)=>Detach();DataContextChanged+=(s,e)=>Bind();}
  void Detach(){if(setting!=null)setting.PropertyChanged-=Changed;setting=null;}
  void Bind(){
   Detach();setting=DataContext as Setting;if(setting==null)return;setting.PropertyChanged+=Changed;
   syncing=true;toggle=null;choice=null;levelChoice=null;friendlyLevels=null;slider=null;number=null;readout=null;valueLabel=null;
   var grid=new Grid();grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(1,GridUnitType.Star)});grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(240)});
   var labels=new StackPanel{Margin=new Thickness(0,0,18,0),VerticalAlignment=VerticalAlignment.Center};
   if(!string.IsNullOrEmpty(setting.DisplayHelp))grid.ToolTip=setting.DisplayHelp;
   title=new TextBlock{Text=setting.Title,FontSize=13,FontWeight=setting.OptionDepth==0?FontWeights.SemiBold:FontWeights.Normal,TextWrapping=TextWrapping.Wrap,ToolTip=setting.label};labels.Children.Add(title);review=new TextBlock{Text="New · choose or keep this value",Foreground=Brushes.Salmon,FontSize=10,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,5,0,0)};labels.Children.Add(review);
   var labelArea=new DockPanel();if(new[]{"RVK_StylePower","RVK_Darkness","RVK_PtLight","RVK_CharLight","RVK_PixelLight"}.Contains(setting.key)){var drawing=new StackPanel{Margin=new Thickness(0,0,14,0),VerticalAlignment=VerticalAlignment.Center};drawing.Children.Add(new SettingIllustration(setting));drawing.Children.Add(new TextBlock{Text="Illustration",FontSize=9,Foreground=new SolidColorBrush(Color.FromRgb(111,139,152)),HorizontalAlignment=HorizontalAlignment.Center,Margin=new Thickness(0,3,0,0)});DockPanel.SetDock(drawing,Dock.Left);labelArea.Children.Add(drawing);}labelArea.Children.Add(labels);grid.Children.Add(labelArea);
   string summary=SettingGuidance.Description(setting);if(summary.Length>0)labels.Children.Insert(1,new TextBlock{Text=summary,FontSize=12,LineHeight=17,Foreground=new SolidColorBrush(Color.FromRgb(158,180,191)),TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,6,0,0)});
   string detail=setting.DisplayHelp;if(!string.IsNullOrEmpty(detail))title.ToolTip=detail;
   var controls=new StackPanel{VerticalAlignment=VerticalAlignment.Center,Margin=new Thickness(10,0,0,0)};Grid.SetColumn(controls,1);grid.Children.Add(controls);
   grid.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});grid.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});
   grid.SizeChanged+=(s,e)=>{bool compact=grid.ActualWidth<600;grid.ColumnDefinitions[1].Width=new GridLength(compact?0:240);Grid.SetColumn(controls,compact?0:1);Grid.SetRow(controls,compact?1:0);controls.Margin=compact?new Thickness(0,10,0,0):new Thickness(10,0,0,0);controls.MaxWidth=compact?300:double.PositiveInfinity;controls.HorizontalAlignment=compact?HorizontalAlignment.Right:HorizontalAlignment.Stretch;};
   if(setting.type==0){toggle=new CheckBox{Style=(Style)FindResource("Toggle"),HorizontalAlignment=HorizontalAlignment.Right};toggle.Checked+=(s,e)=>Send(1);toggle.Unchecked+=(s,e)=>Send(0);controls.Children.Add(toggle);}
   else if(setting.UsesDropdown){choice=new ComboBox{ItemsSource=setting.Options(),MinWidth=180,MaxWidth=200,HorizontalAlignment=HorizontalAlignment.Right};choice.SelectionChanged+=(s,e)=>{if(choice.SelectedItem is Choice item)Send(item.Value);};controls.Children.Add(choice);}
   else{
    friendlyLevels=SettingGuidance.Levels(setting);
    bool simple=friendlyLevels!=null&&friendlyLevels.Count>1;
    if(simple){levelChoice=new ComboBox{MinWidth=220,HorizontalAlignment=HorizontalAlignment.Stretch};System.Windows.Automation.AutomationProperties.SetName(levelChoice,setting.Title+" level");levelChoice.SelectionChanged+=(s,e)=>{if(levelChoice.SelectedItem is Choice item)Send(item.Value);};controls.Children.Add(levelChoice);}
    else {valueLabel=new TextBlock{Text=SettingGuidance.Value(setting),FontSize=14,HorizontalAlignment=HorizontalAlignment.Right,Foreground=new SolidColorBrush(Color.FromRgb(208,229,236))};controls.Children.Add(valueLabel);}
    var finePanel=new StackPanel{Visibility=Visibility.Collapsed,Margin=new Thickness(0,8,0,0)};
    var top=new DockPanel{LastChildFill=false};readout=new TextBlock{Text="Exact value",Foreground=new SolidColorBrush(Color.FromRgb(135,161,170)),FontSize=10,VerticalAlignment=VerticalAlignment.Center,ToolTip="Range: "+setting.min.ToString("0.###")+" to "+setting.max.ToString("0.###")};top.Children.Add(readout);
    number=new TextBox{Width=75,Padding=new Thickness(8,4,8,4),HorizontalContentAlignment=HorizontalAlignment.Right,Margin=new Thickness(10,0,0,0),ToolTip="Range: "+setting.min+" to "+setting.max};DockPanel.SetDock(number,Dock.Right);top.Children.Add(number);finePanel.Children.Add(top);
    number.LostKeyboardFocus+=(s,e)=>CommitText();number.KeyDown+=(s,e)=>{if(e.Key==System.Windows.Input.Key.Enter){CommitText();e.Handled=true;}};
    if(setting.type!=4){slider=new Slider{Minimum=setting.min,Maximum=setting.max,TickFrequency=setting.step>0?setting.step:1,IsSnapToTickEnabled=true,Margin=new Thickness(0,7,0,0),SmallChange=setting.step>0?setting.step:1};slider.ValueChanged+=(s,e)=>Send(e.NewValue);var sliderPanel=new StackPanel();sliderPanel.Children.Add(slider);var ends=SettingGuidance.Ends(setting);var endsRow=new DockPanel();var right=new TextBlock{Text=ends.Item2,FontSize=10,Foreground=new SolidColorBrush(Color.FromRgb(138,165,177)),HorizontalAlignment=HorizontalAlignment.Right};DockPanel.SetDock(right,Dock.Right);endsRow.Children.Add(right);endsRow.Children.Add(new TextBlock{Text=ends.Item1,FontSize=10,Foreground=new SolidColorBrush(Color.FromRgb(138,165,177))});sliderPanel.Children.Add(endsRow);if(simple)finePanel.Children.Add(sliderPanel);else controls.Children.Add(sliderPanel);}
    var tools=new DockPanel{Margin=new Thickness(0,5,0,0)};var reset=new Button{Content="Reset",FontSize=10,Padding=new Thickness(5,3,5,3),Background=Brushes.Transparent,BorderBrush=Brushes.Transparent,HorizontalAlignment=HorizontalAlignment.Right,ToolTip="Restore the RKH default: "+setting.defaultValue.ToString("0.###",CultureInfo.InvariantCulture)};reset.Click+=(s,e)=>Send(setting.defaultValue);DockPanel.SetDock(reset,Dock.Right);tools.Children.Add(reset);
    var fine=new Button{Content="Fine tune ▾",FontSize=10,Padding=new Thickness(0,3,5,3),HorizontalAlignment=HorizontalAlignment.Left,Background=Brushes.Transparent,BorderBrush=Brushes.Transparent,Foreground=new SolidColorBrush(Color.FromRgb(149,181,193))};fine.Click+=(s,e)=>{bool open=finePanel.Visibility!=Visibility.Visible;finePanel.Visibility=open?Visibility.Visible:Visibility.Collapsed;fine.Content=open?"Fine tune ▴":"Fine tune ▾";};tools.Children.Add(fine);controls.Children.Add(tools);controls.Children.Add(finePanel);
   }
   confirm=new Button{Content="Keep current value",Padding=new Thickness(8,4,8,4),Margin=new Thickness(0,6,0,0),HorizontalAlignment=HorizontalAlignment.Right,ToolTip="Save this value as your choice for the new option"};confirm.Click+=(s,e)=>Send(setting.Value);controls.Children.Add(confirm);
   var surface=new Grid();surface.Children.Add(new Border{Background=setting.OptionDepth==0?new SolidColorBrush(Color.FromRgb(22,37,45)):Brushes.Transparent,BorderBrush=new SolidColorBrush(Color.FromRgb(42,61,70)),BorderThickness=new Thickness(0,0,0,1),Padding=new Thickness(22+18*setting.OptionDepth,13,18,13),MinHeight=55,Child=grid});
   guides=new OptionGuideLayer(setting,title);surface.Children.Add(guides);Content=surface;
   Update();syncing=false;
  }
  void Send(double value){if(syncing||setting==null)return;var owner=Window.GetWindow(this) as MainWindow;if(owner==null)return;try{value=setting.Normalize(value);owner.Change(setting,value);}catch(Exception ex){owner.Status("Check this setting.",ex.Message);}Update();}
  void CommitText(){if(number==null||setting==null)return;try{Send(setting.Normalize(SettingGuidance.ParseExact(setting,number.Text)));number.ClearValue(BorderBrushProperty);}catch(Exception ex){number.BorderBrush=Brushes.IndianRed;(Window.GetWindow(this) as MainWindow)?.Status("Enter a valid setting.",ex.Message);}}
  void Changed(object s,PropertyChangedEventArgs e){if(e.PropertyName=="OptionGuides")guides?.InvalidateVisual();else if(e.PropertyName=="Value"||e.PropertyName=="NeedsReview")Update();}
  void Update(){if(setting==null)return;bool was=syncing;syncing=true;try{if(setting.NeedsReview)title.Foreground=Brushes.Salmon;else title.ClearValue(TextBlock.ForegroundProperty);review.Visibility=confirm.Visibility=setting.NeedsReview?Visibility.Visible:Visibility.Collapsed;if(toggle!=null){toggle.IsChecked=setting.Value!=0;toggle.Content=setting.Value!=0?"On":"Off";}if(choice!=null){var options=setting.Options();if(!options.Any(x=>Math.Abs(x.Value-setting.Value)<.00001))options.Add(new Choice{Value=setting.Value,Label="Custom ("+setting.DisplayValue+")"});choice.ItemsSource=options;choice.SelectedItem=options.First(x=>Math.Abs(x.Value-setting.Value)<.00001);}if(levelChoice!=null){var options=SettingGuidance.Levels(setting);if(!options.Any(x=>Math.Abs(x.Value-setting.Value)<.00001))options.Add(new Choice{Value=setting.Value,Label="Custom · "+SettingGuidance.Value(setting)});levelChoice.ItemsSource=options;levelChoice.SelectedItem=options.First(x=>Math.Abs(x.Value-setting.Value)<.00001);}if(valueLabel!=null)valueLabel.Text=SettingGuidance.Value(setting);if(number!=null&&!number.IsKeyboardFocusWithin)number.Text=SettingGuidance.ExactText(setting);if(slider!=null)slider.Value=Math.Max(setting.min,Math.Min(setting.max,setting.Value));guides?.InvalidateVisual();}finally{syncing=was;}}
 }
 sealed class OptionGuideLayer:FrameworkElement {
  readonly Setting setting;readonly FrameworkElement label;
  static readonly Pen pen=CreatePen();
  static Pen CreatePen(){var value=new Pen(new SolidColorBrush(Color.FromRgb(66,107,124)),1){StartLineCap=PenLineCap.Round,EndLineCap=PenLineCap.Round};value.Freeze();return value;}
  public OptionGuideLayer(Setting setting,FrameworkElement label){this.setting=setting;this.label=label;IsHitTestVisible=false;Focusable=false;ClipToBounds=true;}
  protected override void OnRender(DrawingContext drawing){
   base.OnRender(drawing);if(setting.OptionGuides.Count==0||ActualHeight<=0)return;
   double anchor=Math.Max(0,Math.Min(ActualHeight,label.TranslatePoint(new Point(0,label.ActualHeight*.5),this).Y));
   foreach(var guide in setting.OptionGuides){
    double x=17+18*guide.Depth;
    drawing.DrawLine(pen,new Point(x,guide.StartsHere?anchor:0),new Point(x,guide.EndsHere?anchor:ActualHeight));
    if(guide.Branch)drawing.DrawLine(pen,new Point(x,anchor),new Point(21+18*setting.OptionDepth,anchor));
   }
  }
 }
}

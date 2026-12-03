using System;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Media;

namespace Horizon {
 public partial class MainWindow {
  IssueReport preparedSuggestion,savedSuggestion;bool sendingSuggestion,resettingSuggestion;
  internal Func<IssueReport,CancellationToken,Task<string>> SuggestionSender=IssueReports.Send;
  void SuggestionEdited(object sender,System.Windows.Controls.TextChangedEventArgs e){
   if(resettingSuggestion||sendingSuggestion||SendSuggestionButton==null)return;
   preparedSuggestion=null;SuggestionPreview.Text="";SuggestionPreview.Visibility=Visibility.Collapsed;
   SendSuggestionButton.Content="Send suggestion";SendSuggestionButton.IsEnabled=false;SaveSuggestionButton.IsEnabled=false;
   SuggestionMessage.Text="Prepare and review your suggestion before sending.";
   SuggestionMessage.FontWeight=FontWeights.Normal;SuggestionMessage.Foreground=new SolidColorBrush(Color.FromRgb(167,187,195));
  }
  void PrepareSuggestion_Click(object sender,RoutedEventArgs e){
   if(sendingSuggestion)return;
   try{
    if(string.IsNullOrWhiteSpace(SuggestionTitle.Text)||string.IsNullOrWhiteSpace(SuggestionDescription.Text))throw new ArgumentException("Enter a title and describe your suggestion first.");
    preparedSuggestion=IssueReports.Prepare(client,"Horizon suggestion: "+SuggestionTitle.Text,SuggestionDescription.Text,false);savedSuggestion=preparedSuggestion;
    SuggestionPreview.Text=preparedSuggestion.Body;SuggestionPreview.Visibility=Visibility.Visible;
    SendSuggestionButton.Content="Send suggestion";SendSuggestionButton.IsEnabled=true;SaveSuggestionButton.IsEnabled=true;
    SuggestionMessage.Text="Review the text below. Send suggestion emails it privately to dev@asyncstuff.com through asyncstuff.com. A ZIP has also been saved locally. No logs are included.";
    SuggestionMessage.FontWeight=FontWeights.Normal;SuggestionMessage.Foreground=new SolidColorBrush(Color.FromRgb(167,187,195));
   }catch(Exception ex){preparedSuggestion=null;SendSuggestionButton.IsEnabled=false;SaveSuggestionButton.IsEnabled=false;SuggestionPreview.Text="";SuggestionPreview.Visibility=Visibility.Collapsed;SuggestionMessage.Text=ex.Message;}
  }
  async void SendSuggestion_Click(object sender,RoutedEventArgs e){
   if(preparedSuggestion==null||sendingSuggestion)return;
   if(preparedSuggestion.RawTitle!="Horizon suggestion: "+SuggestionTitle.Text||preparedSuggestion.Description!=SuggestionDescription.Text){SuggestionMessage.Text="Your suggestion changed. Prepare and review it again before sending.";return;}
   var reviewed=preparedSuggestion;sendingSuggestion=true;
   SendSuggestionButton.Content="Sending…";SendSuggestionButton.IsEnabled=false;PrepareSuggestionButton.IsEnabled=false;
   SuggestionTitle.IsEnabled=SuggestionDescription.IsEnabled=false;
   try{
    SuggestionMessage.Text="Sending the reviewed suggestion…";
    await SuggestionSender(reviewed,lifetime.Token);
    savedSuggestion=reviewed;preparedSuggestion=null;
    resettingSuggestion=true;
    try{SuggestionTitle.Clear();SuggestionDescription.Clear();SuggestionPreview.Clear();SuggestionPreview.Visibility=Visibility.Collapsed;}
    finally{resettingSuggestion=false;}
    SendSuggestionButton.Content="Suggestion sent";
    SuggestionMessage.Text="Your suggestion has been sent. Enter another idea to prepare a new suggestion.";
    SuggestionMessage.FontWeight=FontWeights.SemiBold;SuggestionMessage.Foreground=Brushes.LightGreen;
   }catch(Exception ex){SendSuggestionButton.Content="Retry suggestion";SuggestionMessage.Text=ex.Message+" Your reviewed suggestion is kept for retry.";}
   finally{
    sendingSuggestion=false;PrepareSuggestionButton.IsEnabled=true;SuggestionTitle.IsEnabled=SuggestionDescription.IsEnabled=true;
    SendSuggestionButton.IsEnabled=preparedSuggestion!=null;SaveSuggestionButton.IsEnabled=(preparedSuggestion??savedSuggestion)!=null;
   }
  }
  void SaveSuggestion_Click(object sender,RoutedEventArgs e){var report=preparedSuggestion??savedSuggestion;if(report==null||!SaveSuggestionButton.IsEnabled)return;try{Process.Start(new ProcessStartInfo("explorer.exe","/select,\""+report.Archive+"\""){UseShellExecute=true});}catch(Exception ex){SuggestionMessage.Text=ex.Message;}}
 }
}

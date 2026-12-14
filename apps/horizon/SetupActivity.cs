using System;
using System.Globalization;
using System.Text.RegularExpressions;
namespace Horizon {
 public sealed class SetupActivity {
  // Workers report progress for individual phases, not an overall percentage.
  static readonly Regex CountedStep=new Regex(@"^(?<stage>[^:]+):\s*(?:sample frame\s+)?(?<done>[0-9][0-9,]*)\s*(?:/|of)\s*(?<total>[0-9][0-9,]*)(?=$|\s|\()",RegexOptions.CultureInvariant);
  public string Message {get;private set;}
  public int Percent {get;private set;}
  public bool Active {get;private set;}
  DateTime started,reported,finished,stepStarted,lastAdvance;
  string step;
  double total,firstDone,latestDone;
  public void Start(string message,DateTime now){
   started=now;step=null;Active=true;Report(message,-1,now);
  }
  public void Report(string message,int percent,DateTime now){
   Message=message;reported=now;
   double done=percent,maximum=percent>=0?100:0;
   int separator=message.IndexOf(':');
   string name=percent>=0&&separator>0?message.Substring(0,separator):message;
   var count=CountedStep.Match(message);
   if(count.Success&&double.TryParse(count.Groups["done"].Value,NumberStyles.AllowThousands,CultureInfo.InvariantCulture,out double completed)&&
      double.TryParse(count.Groups["total"].Value,NumberStyles.AllowThousands,CultureInfo.InvariantCulture,out double available)&&available>0&&completed<=available){
    name=count.Groups["stage"].Value;done=completed;maximum=available;
   }
   Percent=maximum>0?(int)Math.Min(100,100*done/maximum):-1;
   if(name!=step||maximum!=total||done<latestDone){
    step=name;total=maximum;firstDone=latestDone=done;stepStarted=lastAdvance=now;
   }else if(done>latestDone){
    latestDone=done;lastAdvance=now;
   }
  }
  public void Stop(DateTime now){if(Active){finished=now;Active=false;}}
  static string Duration(TimeSpan value){return ((int)Math.Max(0,value.TotalMinutes)).ToString()+":"+Math.Max(0,value.Seconds).ToString("00");}
  public string Timing(DateTime now){
   string result="Elapsed "+Duration((Active?now:finished)-started);
   if(!Active)return result;
   result+=" · Estimated time to finish this step ";
   double window=(lastAdvance-stepStarted).TotalSeconds;
   if(total>0&&latestDone==total)return result+"0:00";
   if(latestDone>firstDone&&window>=2){
    double remaining=(total-latestDone)*window/(latestDone-firstDone)-(now-lastAdvance).TotalSeconds;
    if(remaining>0&&(now-lastAdvance).TotalSeconds<30)
     return result+(remaining>=TimeSpan.FromDays(1).TotalSeconds?"over 24 hours":Duration(TimeSpan.FromSeconds(Math.Ceiling(remaining))));
   }
   if((now-reported).TotalSeconds>=30)return result+"waiting for progress. Open the setup log for details.";
   if((now-lastAdvance).TotalSeconds>=30)return result+(total>0?"waiting for progress":"not available yet");
   return result+"calculating…";
  }
 }
}

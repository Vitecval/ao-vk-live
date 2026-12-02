using System.Collections.Generic;
using System.Text.RegularExpressions;

namespace Horizon {
 public sealed class ReleaseNote {
  public string Title{get;set;}
  public string Body{get;set;}
  public static List<ReleaseNote> Parse(string text){
   text=text??"";
   var headings=Regex.Matches(text,@"^Rubi-Ka Horizon[ \t]+[^\r\n]+\r?$",RegexOptions.Multiline);
   var notes=new List<ReleaseNote>();
   for(int i=0;i<headings.Count;i++){
    var heading=headings[i];int start=heading.Index+heading.Length,end=i+1<headings.Count?headings[i+1].Index:text.Length;
    notes.Add(new ReleaseNote{Title=heading.Value.Trim(),Body=text.Substring(start,end-start).Trim()});
   }
   if(notes.Count==0&&text.Trim().Length>0)notes.Add(new ReleaseNote{Title="Release notes",Body=text.Trim()});
   return notes;
  }
 }
}

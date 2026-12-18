using System;
using System.Globalization;
using System.IO;
using System.Linq;
using Microsoft.Win32;

namespace Horizon {
 internal static class WindowsGameGpuPreference {
  internal const string RegistryPath=@"Software\Microsoft\DirectX\UserGpuPreferences";
  internal const int WindowsDefault=0,HighPerformance=2;
  const string PreferenceName="GpuPreference",SpecificAdapterName="SpecificAdapter";

  internal static string GameExecutable(string client){
   UpdateService.InstalledGraphicsEdition(client,out string loaderDirectory);
   string directory=string.IsNullOrEmpty(loaderDirectory)?client:loaderDirectory;
   string executable=SetupService.GuardUnder(directory,Path.Combine(directory,"AnarchyOnline.exe"));
   if(!File.Exists(executable))throw new IOException("Choose the AO folder containing AnarchyOnline.exe.");
   return executable;
  }

  internal static bool UsesHighPerformance(string executable){
   using(var key=Registry.CurrentUser.OpenSubKey(RegistryPath)){
    return Fields(key?.GetValue(executable,null,RegistryValueOptions.DoNotExpandEnvironmentNames) as string)
     .Any(field=>IsField(field,PreferenceName)&&field.Substring(field.IndexOf('=')+1).Trim()=="2");
   }
  }

  internal static void Set(string executable,int preference){
   if(preference==WindowsDefault&&!HasPreference(executable))return;
   using(var key=Registry.CurrentUser.CreateSubKey(RegistryPath))Write(key,executable,preference);
  }

  static bool HasPreference(string executable){
   using(var key=Registry.CurrentUser.OpenSubKey(RegistryPath)){
    return key?.GetValue(executable,null,RegistryValueOptions.DoNotExpandEnvironmentNames)!=null;
   }
  }

  internal static void Write(RegistryKey key,string executable,int preference){
   if(preference!=WindowsDefault&&preference!=HighPerformance)throw new ArgumentOutOfRangeException(nameof(preference));
   object previous=key.GetValue(executable,null,RegistryValueOptions.DoNotExpandEnvironmentNames);
   if(previous!=null&&(!(previous is string)||key.GetValueKind(executable)!=RegistryValueKind.String))
    throw new IOException("Use Windows Graphics settings to change this custom GPU preference.");
   var fields=Fields(previous as string).Where(field=>!IsField(field,PreferenceName)&&!IsField(field,SpecificAdapterName)).ToList();
   if(preference!=WindowsDefault)fields.Add(PreferenceName+"="+preference.ToString(CultureInfo.InvariantCulture));
   if(fields.Count>0)key.SetValue(executable,string.Join(";",fields)+";",RegistryValueKind.String);
   else if(previous!=null)key.DeleteValue(executable,false);
  }

  static string[] Fields(string value){return (value??"").Split(new[]{';'},StringSplitOptions.RemoveEmptyEntries);}
  static bool IsField(string field,string name){
   int equals=field.IndexOf('=');
   return equals>=0&&field.Substring(0,equals).Trim().Equals(name,StringComparison.OrdinalIgnoreCase);
  }
 }
}

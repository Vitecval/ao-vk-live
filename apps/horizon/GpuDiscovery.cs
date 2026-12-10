using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;

namespace Horizon {
 public sealed class GraphicsCard {
  public string Id="",Name="Automatic · prefer dedicated GPU";public bool Available=true;
  public override string ToString(){return Name;}
 }
 public static class GpuDiscovery {
  [StructLayout(LayoutKind.Sequential)]struct ApplicationInfo{public int type;public IntPtr next,name;public uint version;public IntPtr engine;public uint engineVersion,api;}
  [StructLayout(LayoutKind.Sequential)]struct InstanceInfo{public int type;public IntPtr next;public uint flags;public IntPtr application;public uint layerCount;public IntPtr layers;public uint extensionCount;public IntPtr extensions;}
  [DllImport("vulkan-1.dll",CallingConvention=CallingConvention.Winapi)]static extern int vkCreateInstance(ref InstanceInfo info,IntPtr allocator,out IntPtr instance);
  [DllImport("vulkan-1.dll",CallingConvention=CallingConvention.Winapi)]static extern void vkDestroyInstance(IntPtr instance,IntPtr allocator);
  [DllImport("vulkan-1.dll",CallingConvention=CallingConvention.Winapi)]static extern int vkEnumeratePhysicalDevices(IntPtr instance,ref uint count,IntPtr devices);
  [DllImport("vulkan-1.dll",CallingConvention=CallingConvention.Winapi)]static extern void vkGetPhysicalDeviceProperties2(IntPtr device,IntPtr properties);
  public static bool ValidId(string id){return id!=null&&(id.Length==0||id.Length==32&&id.Any(c=>c!='0')&&id.All(c=>c>='0'&&c<='9'||c>='a'&&c<='f'));}
  static IntPtr Allocate(int bytes){var p=Marshal.AllocHGlobal(bytes);Marshal.Copy(new byte[bytes],0,p,bytes);return p;}
  public static List<GraphicsCard> Read(){
   var result=new List<GraphicsCard>{new GraphicsCard()};IntPtr instance=IntPtr.Zero,app=IntPtr.Zero,devices=IntPtr.Zero,props=IntPtr.Zero,id=IntPtr.Zero;
   try{
    app=Allocate(Marshal.SizeOf(typeof(ApplicationInfo)));Marshal.StructureToPtr(new ApplicationInfo{type=0,api=(1u<<22)|(3u<<12)},app,false);
    var info=new InstanceInfo{type=1,application=app};if(vkCreateInstance(ref info,IntPtr.Zero,out instance)!=0)return result;
    uint count=0;if(vkEnumeratePhysicalDevices(instance,ref count,IntPtr.Zero)!=0||count>64)return result;
    devices=Allocate((int)count*IntPtr.Size);if(vkEnumeratePhysicalDevices(instance,ref count,devices)!=0)return result;
    // Vulkan's native x64 properties structures: header (sType,pNext), then
    // VkPhysicalDeviceProperties / VkPhysicalDeviceIDProperties. Oversized
    // zeroed buffers retain native alignment and space for all core limits.
    props=Allocate(2048);id=Allocate(64);
    for(int i=0;i<count;i++){
     Marshal.WriteInt32(props,1000059001);Marshal.WriteIntPtr(props,8,id);Marshal.WriteInt32(id,1000071004);
     vkGetPhysicalDeviceProperties2(Marshal.ReadIntPtr(devices,i*IntPtr.Size),props);
     uint api=unchecked((uint)Marshal.ReadInt32(props,16));int kind=Marshal.ReadInt32(props,32);
     if(api<((1u<<22)|(3u<<12))||kind==4)continue;
     var bytes=new byte[16];Marshal.Copy(IntPtr.Add(id,16),bytes,0,16);string key=BitConverter.ToString(bytes).Replace("-","").ToLowerInvariant();
     if(!ValidId(key)||result.Any(x=>x.Id==key))continue;
     string name=Marshal.PtrToStringAnsi(IntPtr.Add(props,36))??"Graphics card";
     result.Add(new GraphicsCard{Id=key,Name=name+(kind==2?" · dedicated":kind==1?" · integrated":"")});
    }
   }catch(DllNotFoundException){}catch(EntryPointNotFoundException){}
   finally{foreach(var p in new[]{props,id,devices,app})if(p!=IntPtr.Zero)Marshal.FreeHGlobal(p);if(instance!=IntPtr.Zero)vkDestroyInstance(instance,IntPtr.Zero);}
   return result;
  }
 }
}

using System.Runtime.InteropServices;
namespace Oasis.Control.Telemetry;
public sealed record Metric(string Name,double? Percent,string Detail);
public sealed class Hardware:IDisposable {
 [DllImport("pdh.dll",CharSet=CharSet.Unicode)]static extern uint PdhOpenQuery(string? source,IntPtr data,out IntPtr query);
 [DllImport("pdh.dll",CharSet=CharSet.Unicode,EntryPoint="PdhAddEnglishCounterW")]static extern uint PdhAddEnglishCounter(IntPtr query,string path,IntPtr data,out IntPtr counter);
 [DllImport("pdh.dll")]static extern uint PdhCollectQueryData(IntPtr query);
 [DllImport("pdh.dll")]static extern uint PdhGetFormattedCounterValue(IntPtr counter,uint format,out uint type,out PdhValue value);
 [DllImport("pdh.dll")]static extern uint PdhCloseQuery(IntPtr query);
 [StructLayout(LayoutKind.Explicit,Size=16)]struct PdhValue{[FieldOffset(0)]public uint Status;[FieldOffset(8)]public double Number;}
 [StructLayout(LayoutKind.Sequential)]struct MemoryStatus{public uint Length,Load;public ulong Total,Available,PageTotal,PageAvailable,VirtualTotal,VirtualAvailable,Extended;}
 [DllImport("kernel32.dll",SetLastError=true)] [return:MarshalAs(UnmanagedType.Bool)]static extern bool GlobalMemoryStatusEx(ref MemoryStatus info);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int Init();
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int GetDevice(uint i,out IntPtr device);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int GetUtil(IntPtr device,out Util value);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int GetMemory(IntPtr device,out GpuMemory value);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int GetTemp(IntPtr device,uint sensor,out uint value);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int GetPower(IntPtr device,out uint milliwatts);
 [StructLayout(LayoutKind.Sequential)]struct Util{public uint Gpu,Memory;}
 [StructLayout(LayoutKind.Sequential)]struct GpuMemory{public ulong Total,Free,Used;}
 private IntPtr query,cpu,disk,read,write,latency,library,device;
 private readonly IntPtr[] cores=new IntPtr[Environment.ProcessorCount];
 private GetUtil? gpuUtil;private GetMemory? gpuMem;private GetTemp? gpuTemp;private GetPower? gpuPower;private Init? shutdown;
 private bool primed;
 public Hardware(){
  if(PdhOpenQuery(null,IntPtr.Zero,out query)==0){
   cpu=Add(@"\Processor(_Total)\% Processor Time");disk=Add(@"\PhysicalDisk(_Total)\% Idle Time");
   read=Add(@"\PhysicalDisk(_Total)\Disk Read Bytes/sec");write=Add(@"\PhysicalDisk(_Total)\Disk Write Bytes/sec");latency=Add(@"\PhysicalDisk(_Total)\Avg. Disk sec/Transfer");
   for(int i=0;i<cores.Length;i++)cores[i]=Add($@"\Processor({i})\% Processor Time");
   PdhCollectQueryData(query);
  }
  try{
   if(!NativeLibrary.TryLoad("nvml.dll",out library)){
    var path=System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),"NVIDIA Corporation","NVSMI","nvml.dll");NativeLibrary.TryLoad(path,out library);
   }
   if(library==IntPtr.Zero)return;
   T? Fn<T>(string n) where T:Delegate=>NativeLibrary.TryGetExport(library,n,out var ptr)?Marshal.GetDelegateForFunctionPointer<T>(ptr):null;
   var init=Fn<Init>("nvmlInit_v2");if(init==null||init()!=0)return;
   shutdown=Fn<Init>("nvmlShutdown");var get=Fn<GetDevice>("nvmlDeviceGetHandleByIndex_v2");if(get==null||get(0,out device)!=0){device=IntPtr.Zero;return;}
   gpuUtil=Fn<GetUtil>("nvmlDeviceGetUtilizationRates");gpuMem=Fn<GetMemory>("nvmlDeviceGetMemoryInfo");gpuTemp=Fn<GetTemp>("nvmlDeviceGetTemperature");gpuPower=Fn<GetPower>("nvmlDeviceGetPowerUsage");
  }catch(Exception e){System.Diagnostics.Trace.WriteLine(e);}
 }
 private IntPtr Add(string path)=>PdhAddEnglishCounter(query,path,IntPtr.Zero,out var c)==0?c:IntPtr.Zero;
 private double? Value(IntPtr c)=>c!=IntPtr.Zero&&PdhGetFormattedCounterValue(c,0x200,out _,out var v)==0&&v.Status<=1&&double.IsFinite(v.Number)?v.Number:null;
 private static string P(double? n)=>n.HasValue?$"{n:0}%":"—";
 private static string Rate(double? n)=>n.HasValue?$"{n/1048576:0.0} Mo/s":"—";
 public Metric[] Read(){
  var ok=query!=IntPtr.Zero&&PdhCollectQueryData(query)==0&&primed;primed=true;
  var c=ok?Value(cpu):null;var idle=ok?Value(disk):null;var d=idle.HasValue?Math.Clamp(100-idle.Value,0,100):(double?)null;
  double? g=null,vm=null;string gpuDetail="NVML indisponible",vramDetail="—";
  if(device!=IntPtr.Zero){
   if(gpuUtil!=null&&gpuUtil(device,out var u)==0){g=u.Gpu;gpuDetail=P(g);}
   if(gpuTemp!=null&&gpuTemp(device,0,out var t)==0)gpuDetail+=$" · {t} °C";
   if(gpuPower!=null&&gpuPower(device,out var w)==0)gpuDetail+=$" · {w/1000.0:0} W";
   if(gpuMem!=null&&gpuMem(device,out var m)==0&&m.Total>0){vm=100.0*m.Used/m.Total;vramDetail=$"{m.Used/1073741824.0:0.0} / {m.Total/1073741824.0:0.0} Go";}
  }
  var mem=new MemoryStatus{Length=(uint)Marshal.SizeOf<MemoryStatus>()};double? ram=null;string ramText="—";
  if(GlobalMemoryStatusEx(ref mem)&&mem.Total>0){ram=100.0*(mem.Total-mem.Available)/mem.Total;ramText=$"{(mem.Total-mem.Available)/1073741824.0:0.0} / {mem.Total/1073741824.0:0.0} Go";}
  var coreText=ok?string.Join(" ",cores.Select(x=>P(Value(x)))):"—";
  var ms=ok?Value(latency):null;
  return [new("GPU",g,gpuDetail),new("CPU",c,P(c)+" · "+coreText),new("VRAM",vm,vramDetail),new("RAM",ram,ramText),new("DISQUE",d,P(d)+" · R "+Rate(ok?Value(read):null)+" · W "+Rate(ok?Value(write):null)+(ms.HasValue?$" · {ms*1000:0.0} ms":""))];
 }
 public void Dispose(){if(query!=IntPtr.Zero){PdhCloseQuery(query);query=IntPtr.Zero;}if(library!=IntPtr.Zero){shutdown?.Invoke();NativeLibrary.Free(library);library=IntPtr.Zero;}}
}
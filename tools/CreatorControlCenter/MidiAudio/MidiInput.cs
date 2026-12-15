using System.Runtime.InteropServices;
namespace Oasis.Control.MidiAudio;
public sealed class MidiInput:IDisposable {
 private delegate void Callback(IntPtr input,uint message,IntPtr instance,IntPtr p1,IntPtr p2);
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]struct Caps{
  public ushort Mid,Pid;public uint Driver;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)]public string Name;public uint Support;
 }
 [DllImport("winmm.dll")]static extern uint midiInGetNumDevs();
 [DllImport("winmm.dll",CharSet=CharSet.Unicode,EntryPoint="midiInGetDevCapsW")]static extern uint midiInGetDevCaps(UIntPtr id,out Caps caps,uint size);
 [DllImport("winmm.dll")]static extern uint midiInOpen(out IntPtr handle,uint id,Callback callback,IntPtr instance,uint flags);
 [DllImport("winmm.dll")]static extern uint midiInStart(IntPtr h);
 [DllImport("winmm.dll")]static extern uint midiInStop(IntPtr h);
 [DllImport("winmm.dll")]static extern uint midiInReset(IntPtr h);
 [DllImport("winmm.dll")]static extern uint midiInClose(IntPtr h);
 private readonly Callback callback;
 private IntPtr handle;
 public string Status{get;private set;}="MIDI déconnecté";
 public event Action<string>? Message;
 private readonly Dictionary<string,long> recent=new();
 public MidiInput(){callback=OnMessage;}
 public bool Connected=>handle!=IntPtr.Zero;
 public void Connect(){
  if(Connected)return;
  for(uint i=0;i<midiInGetNumDevs();i++){
   if(midiInGetDevCaps(new UIntPtr(i),out var c,(uint)Marshal.SizeOf<Caps>())!=0||!c.Name.Contains("MPK",StringComparison.OrdinalIgnoreCase))continue;
   var code=midiInOpen(out var h,i,callback,IntPtr.Zero,0x30000);
   if(code!=0){Status=$"MK2 indisponible / port occupé ({code})";return;}
   if(midiInStart(h)!=0){midiInClose(h);Status="MK2 : démarrage refusé";return;}
   handle=h;Status=c.Name+" connecté";return;
  }
  Status="AKAI MPK non détecté";
 }
 private void OnMessage(IntPtr h,uint msg,IntPtr instance,IntPtr p1,IntPtr p2){
  if(msg!=0x3C3)return;uint data=unchecked((uint)p1.ToInt64());var st=(byte)data;var number=(byte)(data>>8);var value=(byte)(data>>16);
  if((st&0xf0)!=0x90||value==0)return;
  var key=$"N:{st&15}:{number}";var now=Environment.TickCount64;
  lock(recent){if(recent.TryGetValue(key,out var last)&&now-last<120)return;recent[key]=now;}
  Message?.Invoke(key);
 }
 public void Disconnect(){var h=handle;handle=IntPtr.Zero;if(h!=IntPtr.Zero){midiInStop(h);midiInReset(h);midiInClose(h);}Status="MIDI libéré";}
 public void Dispose()=>Disconnect();
}
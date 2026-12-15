using System.IO;
using System.Media;
namespace Oasis.Control.MidiAudio;
public sealed class Tones:IDisposable {
 private readonly Dictionary<string,(SoundPlayer Player,MemoryStream Stream)> sounds=new();
 public Tones(){
  Add("select",[500],35);Add("start",[440,540],45);Add("ok",[520,730],80);Add("error",[500,260],100);Add("copy",[880],30);
 }
 private void Add(string name,int[] notes,int milliseconds){
  const int sampleRate=22050;var count=sampleRate*milliseconds/1000;var silence=sampleRate/40;var samples=new List<short>();
  foreach(var hz in notes){for(int i=0;i<count;i++){var envelope=Math.Min(1,i/80.0)*Math.Exp(-4.5*i/count);samples.Add((short)(Math.Sin(2*Math.PI*hz*i/sampleRate)*envelope*6000));}for(int i=0;i<silence;i++)samples.Add(0);}
  var stream=new MemoryStream();using(var b=new BinaryWriter(stream,System.Text.Encoding.ASCII,true)){b.Write(System.Text.Encoding.ASCII.GetBytes("RIFF"));b.Write(36+samples.Count*2);b.Write(System.Text.Encoding.ASCII.GetBytes("WAVEfmt "));b.Write(16);b.Write((short)1);b.Write((short)1);b.Write(sampleRate);b.Write(sampleRate*2);b.Write((short)2);b.Write((short)16);b.Write(System.Text.Encoding.ASCII.GetBytes("data"));b.Write(samples.Count*2);foreach(var s in samples)b.Write(s);}
  stream.Position=0;var player=new SoundPlayer(stream);player.Load();sounds[name]=(player,stream);
 }
 public void Play(string name){try{if(sounds.TryGetValue(name,out var s))s.Player.Play();}catch{}}
 public void Dispose(){foreach(var s in sounds.Values){s.Player.Dispose();s.Stream.Dispose();}}
}
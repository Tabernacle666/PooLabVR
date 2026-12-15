using System.IO;
using System.Text.Json;
namespace Oasis.Control;
public sealed class Settings {
 public string Root {get;set;} = @"D:\GITLINK";
 public string Palette {get;set;} = "Cyan Cloud";
 public Dictionary<string,string> MidiBindings {get;set;} = new();
 public bool MidiEnabled {get;set;} = true;
 public bool SoundEnabled {get;set;} = true;
 public string Selected {get;set;} = "team/audio";
 public Dictionary<string,string> Paths {get;set;} = new();
 public Dictionary<string,string> Tested {get;set;} = new();
 public Dictionary<string,string> CapturePaths {get;set;} = new();
 public Dictionary<string,string> LogPaths {get;set;} = new();
 public static string Home => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"OASIS","CreatorControlCenter");
 private static string FilePath => Path.Combine(Home,"settings.json");
 public static Settings Load() {
  try { if(File.Exists(FilePath)) return JsonSerializer.Deserialize<Settings>(File.ReadAllText(FilePath)) ?? new(); }
  catch(Exception ex) { System.Diagnostics.Trace.WriteLine(ex); }
  return new();
 }
 public void Save() {
  Directory.CreateDirectory(Home);
  var temp=FilePath+".tmp"; File.WriteAllText(temp,JsonSerializer.Serialize(this,new JsonSerializerOptions{WriteIndented=true})); File.Move(temp,FilePath,true);
 }
 public static string Key(TeamConfig t) => t.Branch+"|"+t.Path.ToUpperInvariant();
}
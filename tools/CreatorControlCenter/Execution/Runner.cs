using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text.Json;
using Oasis.Control.Git;
namespace Oasis.Control.Execution;
public sealed class Runner {
 private sealed class Job {public CancellationTokenSource Cancel=new();public volatile Process? Process;public bool Vr; }
 private readonly ConcurrentDictionary<string,Job> jobs=new();
 private readonly object vrGate=new();
 private readonly object diskGate=new();
 public event Action<ConsoleEvent>? Line;
 public event Action<string>? Changed;
 public bool Busy(string branch)=>jobs.ContainsKey(branch);
 public bool AnyBusy=>!jobs.IsEmpty;
 private void Emit(TeamConfig t,string line,bool error=false) {
  // Never persist environment/credentials; git is noninteractive. Redact credential-bearing HTTPS URLs.
  line=System.Text.RegularExpressions.Regex.Replace(line,@"(?i)(https?://)[^\s/@]+@","$1[redacted]@");
  var ev=new ConsoleEvent(DateTimeOffset.Now,t.Branch,line,error);
  Line?.Invoke(ev);
  try {lock(diskGate){Directory.CreateDirectory(Settings.Home);File.AppendAllText(Path.Combine(Settings.Home,"console-"+DateTime.Today.ToString("yyyyMMdd")+".log"),$"{ev.Time:O} [{ev.Branch}] {line}{Environment.NewLine}");}}catch(IOException){}catch(UnauthorizedAccessException){}
 }
 public async Task<CommandResult> Execute(TeamConfig t,Operation op) {
  if(op==Operation.Stop){Stop(t.Branch);return new(0);}
  var vr=op is Operation.Run or Operation.PullCompileRun;
  var job=new Job{Vr=vr};
  lock(vrGate){
   if(jobs.ContainsKey(t.Branch)){Emit(t,"Action déjà en cours.",true);return new(-1);}
   if(vr&&(jobs.Values.Any(j=>j.Vr)||ExistingOasis())){Emit(t,"Une session OASIS existe déjà. Arrêtez-la explicitement.",true);return new(-1);}
   if(!jobs.TryAdd(t.Branch,job))return new(-1);
  }
  Changed?.Invoke(t.Branch);
  try {
   job.Cancel.Token.ThrowIfCancellationRequested();
   if(!await TeamGit.Validate(t).ConfigureAwait(false))throw new InvalidOperationException("Branche ou remote différent du checkout attendu.");
   Emit(t,"Début : "+op);
   Task<int> Invoke(string exe,params string[] args)=>ProcessHost.Stream(t.Path,exe,args,(s,e)=>Emit(t,s,e),p=>job.Process=p,job.Cancel.Token);
   Task<int> Pull()=>Invoke("git.exe","pull","--ff-only","origin",t.Branch);
   Task<int> Batch(string name)=>Invoke("cmd.exe","/d","/c",name);
   async Task<int> Compile(){
     var build=Path.Combine(t.Path,"tools","Build.ps1");
     if(!File.Exists(build))throw new InvalidOperationException("Build.ps1 absent.");
     if(ExistingOasis(t.Path))throw new InvalidOperationException("Binaire en cours d'utilisation.");
     var before=await TeamGit.Read(t.Path,"rev-parse","HEAD").ConfigureAwait(false);
     var clean=await TeamGit.Read(t.Path,"status","--porcelain").ConfigureAwait(false);
     var code=await Invoke("powershell.exe","-NoProfile","-ExecutionPolicy","Bypass","-File",build,"-Target","all").ConfigureAwait(false);
     if(code==0){
      var after=await TeamGit.Read(t.Path,"rev-parse","HEAD").ConfigureAwait(false);
      var now=await TeamGit.Read(t.Path,"status","--porcelain").ConfigureAwait(false);
      if(before!=null&&before==after&&clean==""&&now==""){
       var dir=Path.Combine(t.Path,"build","bin","Release");var exe=Path.Combine(dir,"OASIS.exe");var identity=Path.Combine(dir,"OASIS.session-revision.json");
       using var fs=File.OpenRead(exe);var hash=Convert.ToHexString(await SHA256.HashDataAsync(fs,job.Cancel.Token).ConfigureAwait(false));
       await File.WriteAllTextAsync(identity+".ccc.tmp",JsonSerializer.Serialize(new{revision=before,sha256=hash}),job.Cancel.Token).ConfigureAwait(false);File.Move(identity+".ccc.tmp",identity,true);
      }else Emit(t,"Build terminé ; provenance Git non certifiée (sources modifiées).",true);
     }
     return code;
   }
   string? played=null;
   using var watchCancel=new CancellationTokenSource();
   var watch = vr ? Task.Run(async ()=>{
    while(!watchCancel.IsCancellationRequested){
     if(ExistingOasis(t.Path)){played=await TeamGit.Built(t).ConfigureAwait(false);if(played!=null)return;}
     try{await Task.Delay(750,watchCancel.Token).ConfigureAwait(false);}catch(OperationCanceledException){return;}
    }
   }) : Task.CompletedTask;
   int code;
   try { switch(op){
    case Operation.Pull: code=await Pull().ConfigureAwait(false);break;
    case Operation.Run: code=await Batch("run.bat").ConfigureAwait(false);break;
    case Operation.PullCompileRun:
     // Current shared RunSession -Build performs its own pull. Never duplicate it.
     var script=Path.Combine(t.Path,"tools","RunSession.ps1");
     if(!File.Exists(script))throw new InvalidOperationException("Lanceur non reconnu : configurer ce checkout.");
     var content=await File.ReadAllTextAsync(script,job.Cancel.Token).ConfigureAwait(false);
     if(t.Branch=="team/moteur" || content.Contains("'reset'") || content.Contains("git reset",StringComparison.OrdinalIgnoreCase)){
      code=await Pull().ConfigureAwait(false);if(code!=0)break;
      code=await Compile().ConfigureAwait(false);if(code!=0)break;
      code=await Batch("run.bat").ConfigureAwait(false);break;
     }
     if(!content.Contains("'pull','--ff-only'") && !content.Contains("pull --ff-only")){
      code=await Pull().ConfigureAwait(false);if(code!=0)break;
     }
     code=await Batch("pull_compile_run.bat").ConfigureAwait(false);break;
    case Operation.Compile: code=await Compile().ConfigureAwait(false);break;
    default:throw new ArgumentOutOfRangeException(nameof(op));
   } } finally {watchCancel.Cancel();await watch.ConfigureAwait(false);}
   Emit(t,job.Cancel.IsCancellationRequested?"Action arrêtée.":$"{op} terminé — code {code}",code!=0);
   return new(code,vr?played:await TeamGit.Built(t).ConfigureAwait(false));
  }catch(Exception e){Emit(t,e.Message,true);return new(-1);}
  finally{jobs.TryRemove(t.Branch,out _);job.Cancel.Dispose();Changed?.Invoke(t.Branch);}
 }
 public void Stop(string branch){if(jobs.TryGetValue(branch,out var j)){try{j.Cancel.Cancel();}catch(ObjectDisposedException){}}}
 public static bool ExistingOasis(string? root=null){
  foreach(var p in Process.GetProcessesByName("OASIS")){using(p){if(root==null)return true;try{if(p.MainModule?.FileName.StartsWith(Path.GetFullPath(root)+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase)==true)return true;}catch{return true;}}}
  return false;
 }
}
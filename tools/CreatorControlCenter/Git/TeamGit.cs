using System.IO;
using System.Security.Cryptography;
using System.Text.Json;
using Oasis.Control.Execution;
namespace Oasis.Control.Git;
public static class TeamGit {
 public static async Task<string?> Read(string path,params string[] args) {
  var r=await ProcessHost.Capture(path,"git.exe",args).ConfigureAwait(false);
  return r.Code==0?r.Out.Trim():null;
 }
 public static async Task<bool> Validate(TeamConfig team) {
  var branch=await Read(team.Path,"branch","--show-current").ConfigureAwait(false);
  var remote=await Read(team.Path,"remote","get-url","origin").ConfigureAwait(false);
  return branch==team.Branch && remote!=null && (remote.EndsWith("Tabernacle666/PooLabVR.git",StringComparison.OrdinalIgnoreCase)||remote.EndsWith("Tabernacle666/PooLabVR",StringComparison.OrdinalIgnoreCase));
 }
 public static async Task<Dictionary<string,TeamConfig>> Discover(Settings settings) {
  var paths=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
  if(Directory.Exists(settings.Root)) {
   foreach(var dir in Directory.EnumerateDirectories(settings.Root))paths.Add(dir);
   paths.Add(settings.Root);
  }
  foreach(var path in settings.Paths.Values)if(Directory.Exists(path))paths.Add(path);
  var candidates=await Task.WhenAll(paths.Where(p=>Directory.Exists(Path.Combine(p,".git"))||File.Exists(Path.Combine(p,".git"))).Select(async path=>{
   try {var branch=await Read(path,"branch","--show-current").ConfigureAwait(false); if(branch==null||!Teams.Names.Any(n=>branch=="team/"+n))return null;
    var team=new TeamConfig(branch,Path.GetFullPath(path));return await Validate(team).ConfigureAwait(false)?team:null;
   }catch{return null;}
  })).ConfigureAwait(false);
  var result=new Dictionary<string,TeamConfig>();
  foreach(var group in candidates.OfType<TeamConfig>().GroupBy(t=>t.Branch)) {
   if(settings.Paths.TryGetValue(group.Key,out var preferred)) {
    var exact=group.FirstOrDefault(t=>string.Equals(t.Path,Path.GetFullPath(preferred),StringComparison.OrdinalIgnoreCase)); if(exact!=null)result[group.Key]=exact;
   } else if(group.Count()==1)result[group.Key]=group.First();
  }
  return result;
 }
 public static async Task<string?> Built(TeamConfig team) {
  try {
   var dir=Path.Combine(team.Path,"build","bin","Release"); var exe=Path.Combine(dir,"OASIS.exe"); var sidecar=Path.Combine(dir,"OASIS.session-revision.json");
   if(!File.Exists(exe)||!File.Exists(sidecar))return null;
   using var json=JsonDocument.Parse(File.ReadAllText(sidecar).TrimStart('\uFEFF'));var id=json.RootElement;
   using var fs=File.OpenRead(exe); var hash=Convert.ToHexString(await SHA256.HashDataAsync(fs).ConfigureAwait(false));
   return string.Equals(hash,id.GetProperty("sha256").GetString(),StringComparison.OrdinalIgnoreCase)?id.GetProperty("revision").GetString():null;
  }catch{return null;}
 }
 public static async Task<TeamSnapshot> Snapshot(TeamConfig team,string? tested,bool fetch) {
  if(!await Validate(team).ConfigureAwait(false))return new(team,null,null,null,tested,"Checkout invalide",[]);
  string? error=null;
  if(fetch){var r=await ProcessHost.Capture(team.Path,"git.exe","fetch","--no-tags","origin","refs/heads/"+team.Branch+":refs/remotes/origin/"+team.Branch).ConfigureAwait(false);if(r.Code!=0)error="Fetch échoué (état distant inconnu)";}
  var local=await Read(team.Path,"rev-parse","HEAD").ConfigureAwait(false);
  var remote=error==null?await Read(team.Path,"rev-parse","refs/remotes/origin/"+team.Branch).ConfigureAwait(false):null;
  var logRef=remote??local??"HEAD";
  var history=await Read(team.Path,"log","-n","35","--date=short","--format=%H%x09%ad%x09%s",logRef).ConfigureAwait(false);
  var entries=(history??"").Split('\n',StringSplitOptions.RemoveEmptyEntries).Select(l=>l.TrimEnd('\r').Split('\t',3)).Where(a=>a.Length==3).Select(a=>new CommitInfo(a[0],a[2],a[1])).ToArray();
  var status=local==null?"Inconnu":remote==null?"Distant inconnu":local==remote?"À jour":"Révisions différentes";
  if(local!=null&&remote!=null&&local!=remote){var counts=await Read(team.Path,"rev-list","--left-right","--count",local+"..."+remote).ConfigureAwait(false);if(counts!=null)status="Local / distant : "+counts.Replace('\t','/');}
  return new(team,local,remote,await Built(team).ConfigureAwait(false),tested,status,entries,error);
 }
}
using System.Diagnostics;
using System.IO;
using System.Text;
namespace Oasis.Control.Execution;
public static class ProcessHost {
 public static ProcessStartInfo Info(string cwd,string exe,IEnumerable<string> args) {
  var p=new ProcessStartInfo(exe){WorkingDirectory=cwd,UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
  foreach(var a in args)p.ArgumentList.Add(a);
  p.Environment["GIT_TERMINAL_PROMPT"]="0"; p.Environment["GCM_INTERACTIVE"]="Never";
  return p;
 }
 public static async Task<(int Code,string Out,string Error)> Capture(string cwd,string exe,params string[] args) {
  using var p=new Process{StartInfo=Info(cwd,exe,args)};
  p.Start(); var stdout=p.StandardOutput.ReadToEndAsync(); var stderr=p.StandardError.ReadToEndAsync();
  await p.WaitForExitAsync().ConfigureAwait(false);
  return (p.ExitCode,await stdout.ConfigureAwait(false),await stderr.ConfigureAwait(false));
 }
 public static async Task<int> Stream(string cwd,string exe,string[] args,Action<string,bool> emit,Action<Process?> onProcess,CancellationToken token) {
  using var p=new Process{StartInfo=Info(cwd,exe,args)};
  p.Start(); onProcess(p);
  using var reg=token.Register(()=>{try { if(!p.HasExited)p.Kill(true); }catch(InvalidOperationException){}catch(System.ComponentModel.Win32Exception){}});
  async Task Read(StreamReader reader,bool error){while(await reader.ReadLineAsync().ConfigureAwait(false) is string line)emit(line,error);}
  try { await Task.WhenAll(Read(p.StandardOutput,false),Read(p.StandardError,true),p.WaitForExitAsync()).ConfigureAwait(false); return p.ExitCode; }
  finally { onProcess(null); }
 }
}
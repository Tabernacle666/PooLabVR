using System.IO;
using System.Collections.Specialized;
using System.Windows;
using System.Windows.Media.Imaging;
namespace Oasis.Control.Artifacts;
public sealed record ArtifactPair(string? Image,string? Log);
public static class ArtifactService {
 public static ArtifactPair Find(TeamConfig t,Settings settings){
  IEnumerable<string> Roots(string? custom,params string[] paths)=>custom!=null?[Path.IsPathRooted(custom)?custom:Path.Combine(t.Path,custom)]:paths.Select(p=>Path.Combine(t.Path,p));
  string? Latest(IEnumerable<string> roots,Func<string,bool> allowed){
   FileInfo? newest=null;
   foreach(var root in roots.Distinct(StringComparer.OrdinalIgnoreCase)){
    if(!Directory.Exists(root))continue;
    try{
     foreach(var file in Directory.EnumerateFiles(root,"*",new EnumerationOptions{RecurseSubdirectories=true,MaxRecursionDepth=5,IgnoreInaccessible=true,AttributesToSkip=FileAttributes.ReparsePoint}).Where(allowed)){
      var info=new FileInfo(file);if(info.Length>0&&(newest==null||info.LastWriteTimeUtc>newest.LastWriteTimeUtc))newest=info;
     }
    }catch(IOException){}catch(UnauthorizedAccessException){}
   }
   return newest?.FullName;
  }
  settings.CapturePaths.TryGetValue(t.Branch,out var c);settings.LogPaths.TryGetValue(t.Branch,out var l);
  return new(Latest(Roots(c,"screenshots","captures","build/bin/Release/screenshots","build/bin/Release/captures","diagnostics/sessions"),p=>new[]{".png",".jpg",".jpeg",".bmp"}.Contains(Path.GetExtension(p),StringComparer.OrdinalIgnoreCase)),
    Latest(Roots(l,"logs","diagnostics/sessions",".oasis-local","build/bin/Release/logs"),p=>Path.GetExtension(p).Equals(".log",StringComparison.OrdinalIgnoreCase)));
 }
 public static BitmapImage Image(string path,int width=0){
  using var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete);
  var img=new BitmapImage();img.BeginInit();img.CacheOption=BitmapCacheOption.OnLoad;img.StreamSource=f;if(width>0)img.DecodePixelWidth=width;img.EndInit();img.Freeze();return img;
 }
 public static void CopyImage(string path)=>Clipboard.SetImage(Image(path));
 public static void CopyFile(string path){var files=new StringCollection{path};Clipboard.SetFileDropList(files);}
 public static void CopyText(string path){using var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete);using var reader=new StreamReader(f);Clipboard.SetText(reader.ReadToEnd());}
}
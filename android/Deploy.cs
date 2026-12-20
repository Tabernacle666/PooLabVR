// Windows .NET Framework 4.x. Only the Quest 3S connected via USB is targeted.
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Reflection;
using System.Threading;

public static class QuestDeploy {
    const string Package = "com.oasis.maree.quest3s";
    const string PlatformTools = "https://dl.google.com/android/repository/platform-tools-latest-windows.zip";
    static string adb;
    static string log;
    static void Say(string line) {
        Console.WriteLine(line);
        File.AppendAllText(log, line + Environment.NewLine);
    }
    static string FindAdb(string cache) {
        foreach(string root in new string[]{
            Path.Combine(cache, "google"),
            Environment.GetEnvironmentVariable("ANDROID_SDK_ROOT"),
            Environment.GetEnvironmentVariable("ANDROID_HOME"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Android", "Sdk")}) {
            if(String.IsNullOrEmpty(root)) continue;
            string path=Path.Combine(root,"platform-tools","adb.exe");
            if(File.Exists(path)) return path;
        }
        Say("Telechargement des Platform-Tools Android depuis Google...");
        string zip=Path.Combine(cache,"google.zip");
        ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
        using(WebClient web=new WebClient()) web.DownloadFile(PlatformTools,zip);
        string temp=Path.Combine(cache,Guid.NewGuid().ToString("N"));
        ZipFile.ExtractToDirectory(zip,temp);
        if(!File.Exists(Path.Combine(temp,"platform-tools","adb.exe")))
            throw new Exception("Archive Android incomplete.");
        Directory.Move(temp,Path.Combine(cache,"google"));
        File.Delete(zip);
        return Path.Combine(cache,"google","platform-tools","adb.exe");
    }
    static string Call(string args, bool required) {
        var info=new ProcessStartInfo(adb,"-d "+args);
        info.UseShellExecute=false;
        info.CreateNoWindow=true;
        info.RedirectStandardOutput=true;
        info.RedirectStandardError=true;
        using(var p=Process.Start(info)) {
            var output=p.StandardOutput.ReadToEndAsync();
            var error=p.StandardError.ReadToEndAsync();
            if(!p.WaitForExit(120000)) {
                p.Kill();
                throw new Exception("ADB ne repond plus.");
            }
            string value=(output.Result+"\n"+error.Result).Trim();
            if(required && p.ExitCode!=0) throw new Exception(value);
            return value;
        }
    }
    static void WaitForUsb() {
        Say("Quitte Quest Link. Garde le cable USB branche et mets le casque.");
        Say("Accepte le debogage USB de ce PC dans le casque.");
        string state="";
        for(int i=0;i<90;++i){
            state=Call("get-state",false);
            if(state.Split('\n')[0].Trim()=="device") break;
            if(state.Contains("more than one")) throw new Exception("Ne garde que le Quest branche en USB.");
            if(i%10==0) Say(state+"  (attente du Quest)");
            Thread.Sleep(2000);
        }
        if(state.Split('\n')[0].Trim()!="device")
            throw new Exception("Quest indisponible. Verifie mode developpeur, pilote Oculus ADB et autorisation USB.");
        string model=Call("shell getprop ro.product.model",true);
        string codename=Call("shell getprop ro.product.device",true);
        Say("Appareil USB : "+model+" / "+codename);
        if(model.Replace("_","").Replace(" ","").ToLowerInvariant()!="quest3s" &&
           !codename.Equals("panther",StringComparison.OrdinalIgnoreCase))
            throw new Exception("Cet appareil n'est pas identifie comme Quest 3S. Aucune installation.");
    }
    public static int Main(string[] args) {
        string cache=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"OASIS","Quest3S");
        Directory.CreateDirectory(cache);
        log=Path.Combine(cache,"quest3s.log");
        File.WriteAllText(log,"OASIS Quest 3S "+DateTime.Now+Environment.NewLine);
        try {
            Say("OASIS Maree / Vulkan / Quest 3S");
            string apk=Path.Combine(cache,"OASIS-Quest3S.apk");
            using(var asset=Assembly.GetExecutingAssembly().GetManifestResourceStream("OASIS.apk"))
            using(var file=File.Create(apk)) asset.CopyTo(file);
            adb=FindAdb(cache);
            WaitForUsb();
            Say("Installation de la version de test ARM64...");
            string result=Call("install -r \""+apk+"\"",true);
            Say(result);
            if(!result.Contains("Success")) throw new Exception("Installation non confirmee. Aucune desinstallation automatique.");
            Say(Call("shell am start -W -n "+Package+"/android.app.NativeActivity",true));
            Say("Garde le casque eveille pendant la preparation de la colonie.");
            string pid="", last="";
            for(int i=0;i<90;i++){
                Thread.Sleep(1000);
                string current=Call("shell pidof "+Package,false);
                int number;
                if(!Int32.TryParse(current,out number)) {
                    if(pid!="" || i>=10) break;
                    continue;
                }
                pid=number.ToString();
                last=Call("logcat -d --pid="+pid+" -s OASIS:I AndroidRuntime:E libc:F",false);
                if(last.Contains("First stereo frame submitted")){
                    Say(last);
                    Say("Premiere image stereo soumise. Quand la colonie apparait, tu peux debrancher le cable.");
                    return 0;
                }
            }
            Say(last);
            if(pid!="") Say(Call("logcat -d --pid="+pid+" -s OASIS:I AndroidRuntime:E libc:F",false));
            else Say(Call("logcat -d -t 1500 -s OASIS:I",false));
            throw new Exception("APK installe. Premiere image non confirmee. Verifie le casque et le journal.");
        } catch(Exception e) {
            Say("Erreur : "+e.Message);
            Say("Journal : "+log);
            return 1;
        }
    }
}

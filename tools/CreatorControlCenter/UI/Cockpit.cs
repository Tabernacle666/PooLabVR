using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO;
using System.Media;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;
using Oasis.Control.Artifacts;
using Oasis.Control.Execution;
using Oasis.Control.Git;
using Oasis.Control.Telemetry;
using Oasis.Control.MidiAudio;
namespace Oasis.Control.UI;
public sealed class Cockpit:Window {
 private readonly Settings settings=Settings.Load();
 private readonly Runner runner=new();
 private Dictionary<string,TeamConfig> teams=new();
 private readonly Dictionary<string,TeamSnapshot> snapshots=new();
 private readonly Dictionary<string,string> testedSession=new();
 private readonly ConcurrentQueue<ConsoleEvent> lines=new();
 private readonly Dictionary<string,Button> teamButtons=new();
 private readonly Hardware hardware=new();
 private readonly MidiInput midi=new();
 private readonly Tones tones=new();
 private readonly MetricChart chart=new();
 private readonly TextBlock midiStatus=Text("MIDI",12);
 private string? learning;
 private bool measuring, closing;
 private DateTime nextMetrics=DateTime.MinValue,nextMidi=DateTime.MinValue;
 private readonly TextBlock heading=Text("Équipe",24), revisions=Text("",14), status=Text("",13), logName=Text("Aucun journal",12);
 private readonly TextBox console=new(){IsReadOnly=true,AcceptsReturn=true,FontFamily=new FontFamily("Consolas"),FontSize=13,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Auto,TextWrapping=TextWrapping.NoWrap};
 private readonly ListBox commits=new(){FontSize=14};
 private readonly Image thumbnail=new(){Stretch=Stretch.Uniform};
 private readonly Dictionary<Operation,Button> actions=new();
 private Button? testedButton;
 private ArtifactPair artifacts=new(null,null);
 private DateTime imageStamp;
 private string selected;
 private bool refreshing, scanning;
 private readonly DispatcherTimer timer=new(){Interval=TimeSpan.FromMilliseconds(200)};
 private DateTime nextScan=DateTime.MinValue,nextFetch=DateTime.MinValue;
 public Cockpit(){
  selected=Teams.Names.Contains(settings.Selected.Replace("team/",""))?settings.Selected:"team/audio";
  Theme.Apply(settings.Palette);Title="OASIS — Creator Control Center";FontFamily=new FontFamily("Segoe UI");FontSize=15;
  WindowStyle=WindowStyle.None;WindowState=WindowState.Maximized;MinWidth=960;MinHeight=600;
  SetResourceReference(BackgroundProperty,"Bg");SetResourceReference(ForegroundProperty,"Fg");
  runner.Line+=e=>lines.Enqueue(e);runner.Changed+=_=>Dispatcher.BeginInvoke(new Action(UpdateButtons));
  Content=Build();
  midi.Message+=key=>Dispatcher.BeginInvoke(new Action(()=>OnMidi(key)));
  timer.Tick+=async(_,_)=>{Drain();if(DateTime.Now>=nextMetrics){nextMetrics=DateTime.Now.AddSeconds(1);_=Measure();}if(DateTime.Now>=nextMidi){nextMidi=DateTime.Now.AddSeconds(5);if(settings.MidiEnabled&&!midi.Connected)midi.Connect();midiStatus.Text=midi.Status;}if(DateTime.Now>=nextScan){nextScan=DateTime.Now.AddSeconds(5);await RefreshArtifacts();}if(DateTime.Now>=nextFetch){nextFetch=DateTime.Now.AddMinutes(2);await Refresh(true);}};
  Loaded+=async(_,_)=>{timer.Start();await Refresh(true);};Closing+=(_,e)=>{if(runner.AnyBusy){e.Cancel=true;status.Text="Arrêtez les tâches actives avant de fermer.";return;}closing=true;timer.Stop();midi.Dispose();tones.Dispose();if(!measuring)hardware.Dispose();Save();};
  KeyDown+=(_,e)=>{if(e.Key==Key.F11||e.Key==Key.Escape){ToggleFull();e.Handled=true;}};
 }
 private static TextBlock Text(string s,int size=15)=>new(){Text=s,FontSize=size,TextWrapping=TextWrapping.Wrap,VerticalAlignment=VerticalAlignment.Center};
 private static void Bind(FrameworkElement x,DependencyProperty prop,string key)=>x.SetResourceReference(prop,key);
 private static Button Button(string s,Action click,bool primary=false){
  var b=new Button{Content=s,MinHeight=40,Margin=new Thickness(3),Padding=new Thickness(10,6,10,6),FontWeight=FontWeights.SemiBold,Cursor=Cursors.Hand};
  Bind(b,Control.BackgroundProperty,primary?"Accent":"Panel");Bind(b,Control.ForegroundProperty,primary?"Bg":"Fg");Bind(b,Control.BorderBrushProperty,"Muted");b.Click+=(_,_)=>click();return b;
 }
 private static Border Panel(UIElement content){var b=new Border{Child=content,CornerRadius=new CornerRadius(7),Padding=new Thickness(12),Margin=new Thickness(5)};Bind(b,Border.BackgroundProperty,"Panel");return b;}
 private static void Place(Grid g,UIElement el,int row,int col=0){Grid.SetRow(el,row);Grid.SetColumn(el,col);g.Children.Add(el);}
 private static void Rows(Grid g,params GridLength[] rows){foreach(var h in rows)g.RowDefinitions.Add(new RowDefinition{Height=h});}
 private static GridLength Star(double n=1)=>new(n,GridUnitType.Star);
 private static GridLength Auto=>GridLength.Auto;
 private UIElement Build(){
  var root=new Grid{Margin=new Thickness(12)};Rows(root,Auto,Star(),Auto);
  var top=new DockPanel{LastChildFill=true};
  var palette=new ComboBox{ItemsSource=Theme.Names,SelectedItem=Theme.Names.Contains(settings.Palette)?settings.Palette:Theme.Names[0],Width=190,Margin=new Thickness(4)};
  palette.SelectionChanged+=(_,_)=>{if(palette.SelectedItem is string name){settings.Palette=name;Theme.Apply(name);chart.InvalidateVisual();Save();}};
  var tools=new StackPanel{Orientation=Orientation.Horizontal};
  tools.Children.Add(palette);tools.Children.Add(Button("MIDI",ConfigureMidi));tools.Children.Add(Button("Répertoires",Configure));tools.Children.Add(Button("Actualiser",()=>_=Refresh(true)));tools.Children.Add(Button("F11",ToggleFull));tools.Children.Add(Button("Quitter",Close));DockPanel.SetDock(tools,Dock.Right);top.Children.Add(tools);
  var title=Text("OASIS   /   CREATOR CONTROL CENTER",25);Bind(title,TextBlock.ForegroundProperty,"Accent");top.Children.Add(title);Place(root,top,0);
  var body=new Grid();body.ColumnDefinitions.Add(new ColumnDefinition{Width=Star(20),MinWidth=180});body.ColumnDefinitions.Add(new ColumnDefinition{Width=Star(55),MinWidth=420});body.ColumnDefinitions.Add(new ColumnDefinition{Width=Star(25),MinWidth=235});Place(root,body,1);
  var left=new Grid();Rows(left,Auto,Star());Place(left,Text("ÉQUIPES",18),0);var list=new System.Windows.Controls.Primitives.UniformGrid{Rows=12,Columns=1};
  foreach(var name in Teams.Names){var branch="team/"+name;var b=Button(name.ToUpperInvariant(),()=>Select(branch));b.HorizontalContentAlignment=HorizontalAlignment.Left;b.MinHeight=25;b.Padding=new Thickness(8,3,8,3);teamButtons[branch]=b;list.Children.Add(b);}
  Place(left,list,1);Place(body,Panel(left),0,0);
  var center=new Grid();Rows(center,Auto,Auto,Auto,Auto,Star());
  var info=new StackPanel();info.Children.Add(heading);info.Children.Add(revisions);info.Children.Add(status);Place(center,Panel(info),0);
  var main=Button("PULL · COMPILE · RUN",()=>_=Execute(Operation.PullCompileRun),true);main.MinHeight=65;main.FontSize=22;actions[Operation.PullCompileRun]=main;Place(center,main,1);
  var buttons=new System.Windows.Controls.Primitives.UniformGrid{Columns=5};
  foreach(var op in new[]{Operation.Pull,Operation.Compile,Operation.Run,Operation.Stop}){var b=Button(op.ToString().ToUpperInvariant(),()=>_=Execute(op));actions[op]=b;buttons.Children.Add(b);}
  testedButton=Button("TESTÉ",MarkTested);buttons.Children.Add(testedButton);Place(center,buttons,2);
  Place(center,Text("CONSOLE GLOBALE — toutes les équipes",17),3);Bind(console,Control.BackgroundProperty,"Bg");Bind(console,Control.ForegroundProperty,"Fg");Bind(console,Control.BorderBrushProperty,"Panel");Place(center,console,4);Place(body,center,0,1);
  var right=new Grid();Rows(right,Star(37),Star(35),Star(28));
  var history=new Grid();Rows(history,Auto,Star());Place(history,Text("COMMITS DISTANTS",17),0);Bind(commits,Control.BackgroundProperty,"Bg");Bind(commits,Control.ForegroundProperty,"Fg");Place(history,commits,1);Place(right,Panel(history),0);
  var evidence=new Grid();Rows(evidence,Auto,Star(),Auto,Auto);
  Place(evidence,Text("CAPTURE / JOURNAL",17),0);
  var imageButton=Button("",()=>Copy("image"));imageButton.Content=thumbnail;imageButton.ToolTip="Copier la capture";Place(evidence,imageButton,1);
  Place(evidence,logName,2);var copies=new System.Windows.Controls.Primitives.UniformGrid{Columns=2};copies.Children.Add(Button("LOG FICHIER",()=>Copy("file")));copies.Children.Add(Button("LOG TEXTE",()=>Copy("text")));copies.Children.Add(Button("DOSSIER CAPTURE",()=>OpenFolder(artifacts.Image)));copies.Children.Add(Button("DOSSIER LOG",()=>OpenFolder(artifacts.Log)));Place(evidence,copies,3);Place(right,Panel(evidence),1);
  var meter=new Grid();Rows(meter,Auto,Star());var meterTop=new DockPanel();var range=new ComboBox{ItemsSource=new[]{"60 s","5 min","15 min","60 min"},SelectedIndex=0,Width=85};range.SelectionChanged+=(_,_)=>chart.SetRange(new[]{60,300,900,3600}[Math.Max(0,range.SelectedIndex)]);DockPanel.SetDock(range,Dock.Right);meterTop.Children.Add(range);meterTop.Children.Add(Text("SYSTÈME",17));Place(meter,meterTop,0);Place(meter,chart,1);Place(right,Panel(meter),2);Place(body,right,0,2);
  var bottom=new DockPanel();DockPanel.SetDock(midiStatus,Dock.Right);bottom.Children.Add(midiStatus);bottom.Children.Add(Text("F11 : plein écran / fenêtre   ·   Ctrl+V après copie",12));Bind(midiStatus,TextBlock.ForegroundProperty,"Muted");Place(root,bottom,2);UpdateButtons();return root;
 }
 private void ToggleFull(){if(WindowStyle==WindowStyle.None){WindowState=WindowState.Normal;WindowStyle=WindowStyle.SingleBorderWindow;Width=1280;Height=720;}else{WindowStyle=WindowStyle.None;WindowState=WindowState.Maximized;}}
 private void Save(){try{settings.Save();}catch(Exception ex){status.Text="Configuration : "+ex.Message;}}
 private void Select(string branch){Sound("select");selected=branch;settings.Selected=branch;artifacts=new(null,null);imageStamp=default;thumbnail.Source=null;logName.Text="Recherche…";Save();Render();_=RefreshArtifacts();}
 private async Task Refresh(bool fetch){
  if(refreshing)return;refreshing=true;
  try{
   teams=await TeamGit.Discover(settings);
   var tasks=teams.Values.Select(async t=>{try{return await TeamGit.Snapshot(t,settings.Tested.GetValueOrDefault(Settings.Key(t)),fetch&&!runner.Busy(t.Branch));}catch(Exception ex){return new TeamSnapshot(t,null,null,null,null,"Erreur",[],ex.Message);}}).ToArray();
   foreach(var task in tasks){var s=await task;snapshots[s.Team.Branch]=s;if(s.Error!=null)lines.Enqueue(new(DateTimeOffset.Now,s.Team.Branch,s.Error,true));}
   foreach(var key in snapshots.Keys.Where(k=>!teams.ContainsKey(k)).ToArray())snapshots.Remove(key);Render();
  }catch(Exception ex){status.Text=ex.Message;}finally{refreshing=false;}
 }
 private void Render(){
  heading.Text=selected.ToUpperInvariant();
  if(snapshots.TryGetValue(selected,out var s)){
   string Short(string? x)=>x==null?"?":x[..Math.Min(x.Length,8)];
   revisions.Text=$"{s.Team.Path}\nLocal {Short(s.Local)}   Distant {Short(s.Remote)}   Compilé {Short(s.Built)}   Testé {Short(s.Tested)}";status.Text=s.Status+(s.Error==null?"":" — "+s.Error);
   commits.ItemsSource=s.Commits.Select(c=>$"{Short(c.Sha)}  {c.Date}  {c.Title}"+(c.Sha==s.Tested?"  [TESTÉ]":"")).ToArray();
  }else{revisions.Text="Checkout non détecté ou plusieurs candidats. Configurer le chemin.";status.Text="Indisponible";commits.ItemsSource=null;}
  UpdateButtons();
 }
 private void UpdateButtons(){
  foreach(var (key,b) in teamButtons){var found=teams.ContainsKey(key);var s=snapshots.GetValueOrDefault(key);b.Content=key[5..].ToUpperInvariant()+(runner.Busy(key)?"  • actif":!found?"  —":s?.Remote!=null&&s.Remote!=s.Tested?"  • nouveau":"");Bind(b,Control.ForegroundProperty,key==selected?"Accent":"Fg");}
  var available=teams.ContainsKey(selected);var busy=runner.Busy(selected);
  foreach(var (op,b) in actions)b.IsEnabled=available&&(op==Operation.Stop?busy:!busy);
  if(testedButton!=null)testedButton.IsEnabled=available&&!busy&&testedSession.ContainsKey(selected);
 }
 private async Task Execute(Operation op){
  var branch=selected;if(!teams.TryGetValue(branch,out var t))return;
  if(op==Operation.Stop){runner.Stop(branch);return;}
  Sound("start");var result=await Task.Run(()=>runner.Execute(t,op));
  if(result.ExitCode==0&&(op is Operation.Run or Operation.PullCompileRun)&&result.Revision!=null)testedSession[branch]=result.Revision;
  Sound(result.ExitCode==0?"ok":"error");await Refresh(false);UpdateButtons();
 }
 private void MarkTested(){if(teams.TryGetValue(selected,out var t)&&testedSession.TryGetValue(selected,out var rev)){settings.Tested[Settings.Key(t)]=rev;Save();_=Refresh(false);}}
 private void Drain(){if(lines.IsEmpty)return;var n=0;var atEnd=console.VerticalOffset>=console.ExtentHeight-console.ViewportHeight-4;var text=new System.Text.StringBuilder();while(n++<500&&lines.TryDequeue(out var l))text.AppendLine($"{l.Time:HH:mm:ss} [{l.Branch[5..]}] {(l.Error?"! ":"")}{l.Text}");console.AppendText(text.ToString());if(console.Text.Length>180000)console.Text=console.Text[^120000..];if(atEnd)console.ScrollToEnd();}
 private async Task RefreshArtifacts(){
  if(scanning||!teams.TryGetValue(selected,out var team))return;scanning=true;
  try{var result=await Task.Run(()=>ArtifactService.Find(team,settings));if(selected!=team.Branch)return;
   var stamp=result.Image==null?default:File.GetLastWriteTimeUtc(result.Image);
   if(result.Image!=artifacts.Image||stamp!=imageStamp){thumbnail.Source=result.Image==null?null:ArtifactService.Image(result.Image,450);imageStamp=stamp;}
   artifacts=result;logName.Text=result.Log==null?"Aucun journal":Path.GetFileName(result.Log);
  }catch(Exception e){status.Text="Capture : "+e.Message;}finally{scanning=false;}
 }
 private void OpenFolder(string? path){if(path==null){status.Text="Aucun fichier disponible.";return;}try{var directory=Path.GetDirectoryName(path);if(directory!=null)Process.Start(new ProcessStartInfo(directory){UseShellExecute=true});}catch(Exception ex){status.Text=ex.Message;}}
 private void Copy(string kind){try{if(kind=="image"&&artifacts.Image is string img)ArtifactService.CopyImage(img);else if(artifacts.Log is string log&&kind=="file")ArtifactService.CopyFile(log);else if(artifacts.Log is string txt&&kind=="text")ArtifactService.CopyText(txt);else{status.Text="Aucun fichier disponible.";return;}Sound("copy");status.Text="Copié dans le presse-papier.";}catch(Exception e){status.Text=e.Message;}}
 private void Sound(string name){if(settings.SoundEnabled)tones.Play(name);}
 private async Task Measure(){if(measuring)return;measuring=true;try{var sample=await Task.Run(hardware.Read);if(!closing)chart.Add(sample);}catch(Exception ex){System.Diagnostics.Trace.WriteLine(ex);}finally{measuring=false;if(closing)hardware.Dispose();}}
 private void OnMidi(string key){
  if(!settings.MidiEnabled)return;
  if(learning!=null){foreach(var old in settings.MidiBindings.Where(x=>x.Value==learning||x.Key==key).Select(x=>x.Key).ToArray())settings.MidiBindings.Remove(old);settings.MidiBindings[key]=learning;status.Text="MIDI : "+learning+" ← "+key;learning=null;Save();Sound("copy");return;}
  if(!settings.MidiBindings.TryGetValue(key,out var action))return;
  if(action.StartsWith("team/")&&Teams.Names.Contains(action[5..]))Select(action);
  else if(Enum.TryParse<Operation>(action,out var op)&&op!=Operation.Stop)_=Execute(op);
 }
 private void ConfigureMidi(){
  var dlg=new Window{Title="AKAI MPK Mini MK2",Owner=this,Width=600,Height=450,WindowStartupLocation=WindowStartupLocation.CenterOwner};
  var stack=new StackPanel{Margin=new Thickness(18)};
  var enabled=new CheckBox{Content="Activer le port MIDI du cockpit",IsChecked=settings.MidiEnabled};stack.Children.Add(enabled);
  enabled.Click+=(_,_)=>{settings.MidiEnabled=enabled.IsChecked==true;if(settings.MidiEnabled)midi.Connect();else midi.Disconnect();midiStatus.Text=midi.Status;Save();};
  var sound=new CheckBox{Content="Confirmations sonores",IsChecked=settings.SoundEnabled};stack.Children.Add(sound);sound.Click+=(_,_)=>{settings.SoundEnabled=sound.IsChecked==true;Save();};
  var choices=Teams.Names.Select(n=>"team/"+n).Concat(new[]{"Pull","Compile","Run","PullCompileRun"}).ToArray();
  var choice=new ComboBox{ItemsSource=choices,SelectedIndex=0,Margin=new Thickness(0,12,0,8)};stack.Children.Add(Text("Choisir l'action, cliquer Apprendre puis presser le pad physique."));stack.Children.Add(choice);
  stack.Children.Add(Button("Apprendre le prochain pad",()=>{learning=choice.SelectedItem as string;status.Text="MIDI : attente du pad pour "+learning;dlg.Close();}));
  stack.Children.Add(Button("Effacer le mapping choisi",()=>{foreach(var key in settings.MidiBindings.Where(x=>x.Value==(string?)choice.SelectedItem).Select(x=>x.Key).ToArray())settings.MidiBindings.Remove(key);Save();}));
  stack.Children.Add(Text(string.Join("\n",settings.MidiBindings.Select(x=>x.Key+" → "+x.Value)),12));
  stack.Children.Add(Button("Libérer le port pour OASIS audio",()=>{settings.MidiEnabled=false;midi.Disconnect();midiStatus.Text=midi.Status;Save();dlg.Close();}));
  dlg.Content=new ScrollViewer{Content=stack,VerticalScrollBarVisibility=ScrollBarVisibility.Auto};dlg.ShowDialog();
 }
 private void Configure(){
  var dlg=new Window{Title="Répertoires OASIS",Owner=this,Width=760,Height=520,WindowStartupLocation=WindowStartupLocation.CenterOwner};
  var stack=new StackPanel{Margin=new Thickness(18)};var root=new TextBox{Text=settings.Root,Margin=new Thickness(0,5,0,12)};stack.Children.Add(Text("Racine des checkouts"));stack.Children.Add(root);
  stack.Children.Add(Text("Chemin explicite : "+selected));var path=new TextBox{Text=settings.Paths.GetValueOrDefault(selected,"")};stack.Children.Add(path);
  stack.Children.Add(Text("Dossier captures (optionnel)"));var capture=new TextBox{Text=settings.CapturePaths.GetValueOrDefault(selected,"")};stack.Children.Add(capture);
  stack.Children.Add(Text("Dossier journaux (optionnel)"));var log=new TextBox{Text=settings.LogPaths.GetValueOrDefault(selected,"")};stack.Children.Add(log);
  stack.Children.Add(Button("Enregistrer",()=>{settings.Root=root.Text.Trim();void Set(Dictionary<string,string> d,string val){if(string.IsNullOrWhiteSpace(val))d.Remove(selected);else d[selected]=val.Trim();}Set(settings.Paths,path.Text);Set(settings.CapturePaths,capture.Text);Set(settings.LogPaths,log.Text);Save();dlg.Close();_=Refresh(true);}));
  dlg.Content=stack;dlg.ShowDialog();
 }
}
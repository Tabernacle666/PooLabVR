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
namespace Oasis.Control.UI;
public sealed class Cockpit:Window {
 private readonly Settings settings=Settings.Load();
 private readonly Runner runner=new();
 private Dictionary<string,TeamConfig> teams=new();
 private readonly Dictionary<string,TeamSnapshot> snapshots=new();
 private readonly Dictionary<string,string> testedSession=new();
 private readonly ConcurrentQueue<ConsoleEvent> lines=new();
 private readonly Dictionary<string,Button> teamButtons=new();
 private readonly TextBlock heading=Text("Équipe",24), revisions=Text("",14), status=Text("",13), logName=Text("Aucun journal",12), metrics=Text("Télémétrie : non raccordée",14);
 private readonly TextBox console=new(){IsReadOnly=true,AcceptsReturn=true,FontFamily=new FontFamily("Consolas"),FontSize=13,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Auto,TextWrapping=TextWrapping.NoWrap};
 private readonly ListBox commits=new(){FontSize=14};
 private readonly Image thumbnail=new(){Stretch=Stretch.Uniform};
 private readonly Dictionary<Operation,Button> actions=new();
 private Button? testedButton;
 private ArtifactPair artifacts=new(null,null);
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
  timer.Tick+=async(_,_)=>{Drain();if(DateTime.Now>=nextScan){nextScan=DateTime.Now.AddSeconds(5);await RefreshArtifacts();}if(DateTime.Now>=nextFetch){nextFetch=DateTime.Now.AddMinutes(2);await Refresh(true);}};
  Loaded+=async(_,_)=>{timer.Start();await Refresh(true);};Closing+=(_,e)=>{if(runner.AnyBusy){e.Cancel=true;status.Text="Arrêtez les tâches actives avant de fermer.";return;}timer.Stop();Save();};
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
  palette.SelectionChanged+=(_,_)=>{if(palette.SelectedItem is string name){settings.Palette=name;Theme.Apply(name);Save();}};
  var tools=new StackPanel{Orientation=Orientation.Horizontal};
  tools.Children.Add(palette);tools.Children.Add(Button("Répertoires",Configure));tools.Children.Add(Button("Actualiser",()=>_=Refresh(true)));tools.Children.Add(Button("F11",ToggleFull));tools.Children.Add(Button("Quitter",Close));DockPanel.SetDock(tools,Dock.Right);top.Children.Add(tools);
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
  Place(evidence,logName,2);var copies=new System.Windows.Controls.Primitives.UniformGrid{Columns=2};copies.Children.Add(Button("LOG FICHIER",()=>Copy("file")));copies.Children.Add(Button("LOG TEXTE",()=>Copy("text")));Place(evidence,copies,3);Place(right,Panel(evidence),1);
  Place(right,Panel(metrics),2);Place(body,right,0,2);
  var bottom=Text("F11 : plein écran / fenêtre   ·   MIDI : non raccordé   ·   Ctrl+V après copie",12);Bind(bottom,TextBlock.ForegroundProperty,"Muted");Place(root,bottom,2);UpdateButtons();return root;
 }
 private void ToggleFull(){if(WindowStyle==WindowStyle.None){WindowState=WindowState.Normal;WindowStyle=WindowStyle.SingleBorderWindow;Width=1280;Height=720;}else{WindowStyle=WindowStyle.None;WindowState=WindowState.Maximized;}}
 private void Save(){try{settings.Save();}catch(Exception ex){status.Text="Configuration : "+ex.Message;}}
 private void Select(string branch){selected=branch;settings.Selected=branch;artifacts=new(null,null);thumbnail.Source=null;logName.Text="Recherche…";Save();Render();_=RefreshArtifacts();}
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
  SystemSounds.Asterisk.Play();var result=await Task.Run(()=>runner.Execute(t,op));
  if(result.ExitCode==0&&(op is Operation.Run or Operation.PullCompileRun)&&result.Revision!=null)testedSession[branch]=result.Revision;
  (result.ExitCode==0?SystemSounds.Asterisk:SystemSounds.Hand).Play();await Refresh(false);UpdateButtons();
 }
 private void MarkTested(){if(teams.TryGetValue(selected,out var t)&&testedSession.TryGetValue(selected,out var rev)){settings.Tested[Settings.Key(t)]=rev;Save();_=Refresh(false);}}
 private void Drain(){var n=0;var atEnd=console.SelectionStart>=console.Text.Length-1;while(n++<200&&lines.TryDequeue(out var l))console.AppendText($"{l.Time:HH:mm:ss} [{l.Branch[5..]}] {(l.Error?"! ":"")}{l.Text}\n");if(console.Text.Length>180000)console.Text=console.Text[^120000..];if(atEnd||!console.IsKeyboardFocusWithin)console.ScrollToEnd();}
 private async Task RefreshArtifacts(){
  if(scanning||!teams.TryGetValue(selected,out var team))return;scanning=true;
  try{var result=await Task.Run(()=>ArtifactService.Find(team,settings));if(selected!=team.Branch)return;
   if(result.Image!=artifacts.Image){thumbnail.Source=result.Image==null?null:ArtifactService.Image(result.Image,450);}
   artifacts=result;logName.Text=result.Log==null?"Aucun journal":Path.GetFileName(result.Log);
  }catch(Exception e){status.Text="Capture : "+e.Message;}finally{scanning=false;}
 }
 private void Copy(string kind){try{if(kind=="image"&&artifacts.Image is string img)ArtifactService.CopyImage(img);else if(artifacts.Log is string log&&kind=="file")ArtifactService.CopyFile(log);else if(artifacts.Log is string txt&&kind=="text")ArtifactService.CopyText(txt);else return;SystemSounds.Asterisk.Play();status.Text="Copié dans le presse-papier.";}catch(Exception e){status.Text=e.Message;}}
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
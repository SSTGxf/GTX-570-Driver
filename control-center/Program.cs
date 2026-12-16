using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Management;
using System.Net;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: System.Reflection.AssemblyVersion("0.5.8.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("0.5.8-RC")]

namespace Ferrox.ControlCenter {
    internal sealed class Adapter {
        public string Id, Provider, Driver, Inf, Name;
        public int Problem;
        public static bool Supported(string id) {
            return Regex.IsMatch(id ?? "", @"^PCI\\VEN_10DE&DEV_(1081|1086)&", RegexOptions.IgnoreCase);
        }
        public static Adapter Read() {
            using(var query = new ManagementObjectSearcher(
                "SELECT DeviceID,ConfigManagerErrorCode,Name FROM Win32_PnPEntity WHERE PNPClass='Display' AND Present=True"))
            using(var devices = query.Get()) {
                var found = devices.Cast<ManagementObject>().Where(x => Supported((string)x["DeviceID"])).ToList();
                if(found.Count != 1) throw new InvalidOperationException("Expected one present GTX 570. Found " + found.Count + ".");
                var device = found[0];
                var gpu = new Adapter {
                    Id=(string)device["DeviceID"], Name=(string)device["Name"],
                    Problem=device["ConfigManagerErrorCode"] == null ? -1 : Convert.ToInt32(device["ConfigManagerErrorCode"])
                };
                using(var drivers = new ManagementObjectSearcher(
                    "SELECT DeviceID,DriverProviderName,DriverVersion,InfName FROM Win32_PnPSignedDriver WHERE DeviceClass='DISPLAY'"))
                using(var records = drivers.Get()) {
                    var driver = records.Cast<ManagementObject>().Single(x =>
                        String.Equals((string)x["DeviceID"],gpu.Id,StringComparison.OrdinalIgnoreCase));
                    gpu.Provider=(string)driver["DriverProviderName"];
                    gpu.Driver=(string)driver["DriverVersion"];
                    gpu.Inf=(string)driver["InfName"];
                }
                return gpu;
            }
        }
        public override string ToString() {
            return Name + Environment.NewLine + Provider + "   /   " + Driver + "   /   " + Inf +
                Environment.NewLine + (Problem==0 ? "Started" : Problem==14 ? "Restart required (Code 14)" : "Device status code " + Problem)
                + Environment.NewLine + Id;
        }
    }

    internal sealed class Preferences {
        public string Channel {get;set;}
        public bool Download {get;set;}
        public bool Background {get;set;}
        public Preferences() { Channel="Stable"; Download=true; }
    }
    internal sealed class Release {
        public string tag_name {get;set;}
        public bool draft {get;set;}
        public bool prerelease {get;set;}
        public string body {get;set;}
        public Asset[] assets {get;set;}
    }
    internal sealed class Asset {
        public string name {get;set;}
    }
    internal sealed class Manifest {
        public string Tag {get;set;}
        public string Channel {get;set;}
        public string Sha256 {get;set;}
        public string Device {get;set;}
        public string Driver {get;set;}
        public int MinBuild {get;set;}
        public long Size {get;set;}
        public string Subsystem {get;set;}
    }
    internal sealed class Pending {
        public string Id {get;set;}
        public string Target {get;set;}
        public string Previous {get;set;}
        public string Tag {get;set;}
    }

    internal static class Storage {
        public static string Root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Ferrox","Panel");
        public static string FilePath(string name) { return Path.Combine(Root,name); }
        public static T Read<T>(string name) where T:new() {
            var path=FilePath(name);
            return File.Exists(path) ? new JavaScriptSerializer().Deserialize<T>(File.ReadAllText(path)) : new T();
        }
        public static void Write(string name,object data) {
            var path=FilePath(name);
            var temp=path+"."+Guid.NewGuid().ToString("N");
            try {
                File.WriteAllText(temp,new JavaScriptSerializer().Serialize(data));
                if(File.Exists(path)) File.Replace(temp,path,null);
                else File.Move(temp,path);
            } finally { File.Delete(temp); }
        }
        public static void Log(string message) {
            File.AppendAllText(FilePath("history.log"), DateTime.Now.ToString("g")+"  "+message.Replace('\n',' ').Replace('\r',' ')+Environment.NewLine);
        }
        public static string Health(Pending pending, Adapter gpu) {
            if(gpu.Id!=pending.Id) return "Target changed. Review the hardware before continuing.";
            if(gpu.Problem==14) return "Restart required. Save work and restart Windows, then reopen the Panel.";
            if(gpu.Problem!=0) return "Startup failed or unavailable. Review recovery logs. Code "+gpu.Problem;
            if(gpu.Provider=="Ferrox Project" && gpu.Driver==pending.Target) return "Ferrox started with the expected driver "+gpu.Driver;
            if(gpu.Inf==pending.Previous) return "Original driver active. Diagnostic restored or installation cancelled.";
            return "Different driver active. Check the binding record.";
        }
        public static string Reconcile(Adapter gpu) {
            if(!File.Exists(FilePath("pending.json"))) return "";
            var pending=Read<Pending>("pending.json");
            string result=Health(pending,gpu);
            if(gpu.Id==pending.Id && gpu.Problem==0 &&
                (gpu.Inf==pending.Previous || (gpu.Provider=="Ferrox Project" && gpu.Driver==pending.Target))) {
                Log(pending.Tag+"  "+result);
                File.Delete(FilePath("pending.json"));
            }
            return result;
        }
    }

    internal static class Updates {
        public const string Repo="https://github.com/SSTGxf/GTX-570-Driver";
        public static readonly string[] Channels={"Stable","Beta","Developer","Laboratory"};
        public static Version Rank(string tag,string channel) {
            var m=Regex.Match(tag??"", @"^v(\d{1,5}\.\d{1,5}\.\d{1,5})(?:-(beta|dev|lab|rc)(?:\.(\d{1,5}))?)?$",RegexOptions.IgnoreCase);
            if(!m.Success) return null;
            string suffix=m.Groups[2].Value.ToLowerInvariant();
            string actual=suffix==""?"Stable":suffix=="beta"?"Beta":suffix=="lab"?"Laboratory":"Developer";
            if(channel!=actual) return null;
            int sequence=m.Groups[3].Success?Int32.Parse(m.Groups[3].Value):0;
            int order=suffix==""?300000:suffix=="rc"?200000:sequence;
            if(suffix=="rc") order+=sequence;
            return new Version(m.Groups[1].Value+"."+order);
        }
        public static Release Select(Release[] releases,string channel) {
            return releases.Where(x=>!x.draft && !(channel=="Stable" && x.prerelease) &&
                Rank(x.tag_name,channel)!=null && x.assets!=null &&
                new[]{"FerroxSetup.exe","ferrox.json","ferrox.sig"}.All(n=>x.assets.Any(a=>a.name==n)))
                .OrderByDescending(x=>Rank(x.tag_name,channel)).FirstOrDefault();
        }
        static HttpWebRequest Request(string url) {
            var req=(HttpWebRequest)WebRequest.Create(url);
            req.UserAgent="Ferrox-Panel/0.5.8";
            req.Timeout=20000;
            req.ReadWriteTimeout=30000;
            return req;
        }
        static byte[] Fetch(string url,int limit) {
            using(var response=Request(url).GetResponse())
            using(var stream=response.GetResponseStream())
            using(var buffer=new MemoryStream()) {
                var bytes=new byte[16384];
                int count;
                while((count=stream.Read(bytes,0,bytes.Length))>0) {
                    if(buffer.Length+count>limit) throw new InvalidDataException("Release metadata exceeds limit.");
                    buffer.Write(bytes,0,count);
                }
                return buffer.ToArray();
            }
        }
        public static Release Latest(string channel) {
            var data=Fetch("https://api.github.com/repos/SSTGxf/GTX-570-Driver/releases?per_page=100",4194304);
            return Select(new JavaScriptSerializer{MaxJsonLength=4194304}.Deserialize<Release[]>(Encoding.UTF8.GetString(data)),channel);
        }
        static string Base(string tag) { return Repo+"/releases/download/"+tag+"/"; }
        public static Manifest Verify(byte[] json,byte[] signature,X509Certificate2 cert) {
            using(var key=cert.GetRSAPublicKey()) {
                if(key==null || key.KeySize<2048 || !key.VerifyData(json,signature,HashAlgorithmName.SHA256,RSASignaturePadding.Pkcs1))
                    throw new CryptographicException("Invalid Ferrox release signature.");
            }
            return new JavaScriptSerializer().Deserialize<Manifest>(Encoding.UTF8.GetString(json));
        }
        public static void Validate(Manifest m,string tag,string channel,Adapter gpu,int build) {
            Version version;
            if(m==null || m.Tag!=tag || m.Channel!=channel || Rank(tag,channel)==null ||
                Rank(tag,channel)<=Rank("v0.5.8-RC","Developer") ||
                !Version.TryParse(m.Driver,out version) || version.Revision<0 ||
                !Regex.IsMatch(m.Sha256??"", @"\A[a-fA-F0-9]{64}\z") || m.Size<=0 || m.Size>536870912 ||
                build<Math.Max(m.MinBuild,19041) || !Environment.Is64BitOperatingSystem ||
                !Adapter.Supported(gpu.Id) || !gpu.Id.StartsWith(@"PCI\VEN_10DE&DEV_"+m.Device+"&",StringComparison.OrdinalIgnoreCase) ||
                !Regex.IsMatch(m.Device??"","^(1081|1086)$") ||
                (!String.IsNullOrEmpty(m.Subsystem) && (!Regex.IsMatch(m.Subsystem,"^[A-Fa-f0-9]{8}$") ||
                    gpu.Id.IndexOf("&SUBSYS_"+m.Subsystem+"&",StringComparison.OrdinalIgnoreCase)<0)))
                throw new InvalidDataException("Release version, hardware, OS or manifest mismatch.");
        }
        public static Manifest GetManifest(Release release,string channel,Adapter gpu) {
            string path=Storage.FilePath("release.cer");
            if(!File.Exists(path)) throw new InvalidOperationException("Import the maintainer's verified release certificate in Settings first.");
            var url=Base(release.tag_name);
            var manifest=Verify(Fetch(url+"ferrox.json",32768),Fetch(url+"ferrox.sig",2048),new X509Certificate2(path));
            int build=Convert.ToInt32(Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion","CurrentBuildNumber","0"));
            Validate(manifest,release.tag_name,channel,gpu,build);
            return manifest;
        }
        public static void CheckFile(Stream stream,Manifest m) {
            using(var hash=SHA256.Create()) {
                if(stream.Length!=m.Size || !String.Equals(BitConverter.ToString(hash.ComputeHash(stream)).Replace("-",""),m.Sha256,StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("Setup package failed SHA-256 or length verification.");
            }
        }
        public static string Download(Manifest m) {
            string path=Storage.FilePath(m.Sha256+".exe");
            if(File.Exists(path)) {
                try {
                    using(var cached=File.OpenRead(path)) CheckFile(cached,m);
                    return path;
                } catch(InvalidDataException) { File.Delete(path); }
            }
            string partial=path+".part";
            using(var file=new FileStream(partial,FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)) {
                if(file.Length>m.Size) file.SetLength(0);
                if(file.Length<m.Size) {
                    var req=Request(Base(m.Tag)+"FerroxSetup.exe");
                    if(file.Length>0) req.AddRange(file.Length);
                    using(var response=(HttpWebResponse)req.GetResponse())
                    using(var input=response.GetResponseStream()) {
                        if(response.StatusCode==HttpStatusCode.OK) file.SetLength(0);
                        file.Position=file.Length;
                        var bytes=new byte[65536];
                        int count;
                        while((count=input.Read(bytes,0,bytes.Length))>0) {
                            if(file.Length+count>m.Size) throw new InvalidDataException("Oversize package.");
                            file.Write(bytes,0,count);
                        }
                    }
                }
                file.Position=0;
                try { CheckFile(file,m); } catch { file.SetLength(0); throw; }
            }
            File.Move(partial,path);
            return path;
        }
    }
    internal static class Theme {
        public static readonly Color Bg=Color.FromArgb(18,19,22), Sidebar=Color.FromArgb(23,24,28), Panel=Color.FromArgb(30,32,37), Border=Color.FromArgb(49,51,57),
            Text=Color.FromArgb(242,242,246), Muted=Color.FromArgb(158,163,176), Red=Color.FromArgb(184,51,62), Green=Color.FromArgb(104,199,153);
        public static Font Font(float n,FontStyle style=FontStyle.Regular) {return new Font("Segoe UI",n,style);}
    }
    internal sealed class MainWindow : Form {
        readonly Dictionary<string,Button> navigation=new Dictionary<string,Button>();
        readonly Panel body;
        readonly Label headerStatus;
        Preferences settings;
        string page, status="Ready", hardware="Reading Windows adapter status...";
        Release latest;
        bool busy;
        readonly Timer timer=new Timer { Interval=21600000 };
        public MainWindow() {
            Text="Ferrox Control Center | v0.5.8-RC";ClientSize=new Size(1180,760);MinimumSize=new Size(1080,700);
            StartPosition=FormStartPosition.CenterScreen;BackColor=Theme.Bg;ForeColor=Theme.Text;Font=Theme.Font(10);
            AutoScaleMode=AutoScaleMode.Dpi;
            var shell=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=2,RowCount=1,Margin=Padding.Empty,Padding=Padding.Empty};
            shell.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,222));shell.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            Controls.Add(shell);
            var side=new TableLayoutPanel {Dock=DockStyle.Fill,BackColor=Theme.Sidebar,ColumnCount=1,RowCount=3,Margin=Padding.Empty,Padding=new Padding(16,24,16,16)};
            side.RowStyles.Add(new RowStyle(SizeType.Absolute,92));side.RowStyles.Add(new RowStyle(SizeType.Percent,100));side.RowStyles.Add(new RowStyle(SizeType.Absolute,82));
            shell.Controls.Add(side,0,0);
            var brand=new Panel {Dock=DockStyle.Fill};
            var mark=LabelText("FERROX",26,Theme.Text,true);mark.Location=new Point(4,2);brand.Controls.Add(mark);
            var sub=LabelText("CONTROL CENTER",9,Theme.Muted,true);sub.Location=new Point(6,43);brand.Controls.Add(sub);side.Controls.Add(brand,0,0);
            var nav=new FlowLayoutPanel {Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,AutoScroll=true};
            foreach(string name in new[]{"Overview","Drivers","Hardware","Recovery","History","Settings"}) {
                var b=MakeButton(name,false);b.Width=184;b.Height=45;b.TextAlign=ContentAlignment.MiddleLeft;b.Padding=new Padding(13,0,0,0);b.Margin=new Padding(0,0,0,5);
                string selected=name;b.Click+=delegate{ShowPage(selected);};navigation.Add(name,b);nav.Controls.Add(b);
            }
            side.Controls.Add(nav,0,1);
            var foot=new Panel {Dock=DockStyle.Fill};var tag=LabelText("v0.5.8-RC",10,Theme.Green,true);tag.Location=new Point(4,8);foot.Controls.Add(tag);
            var desc=LabelText("GTX 570 / GF110",9,Theme.Muted);desc.Location=new Point(4,35);foot.Controls.Add(desc);side.Controls.Add(foot,0,2);
            var main=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=2,Margin=Padding.Empty,Padding=new Padding(26,20,26,18)};
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,48));main.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.Controls.Add(main,1,0);
            var header=new Panel{Dock=DockStyle.Fill};var context=LabelText("SYSTEM  /  GTX 570",10,Theme.Muted,true);context.Location=new Point(0,8);header.Controls.Add(context);
            headerStatus=LabelText("",10,Theme.Green,true);headerStatus.Dock=DockStyle.Right;headerStatus.TextAlign=ContentAlignment.TopRight;headerStatus.Padding=new Padding(0,8,0,0);header.Controls.Add(headerStatus);main.Controls.Add(header,0,0);
            body=new Panel{Dock=DockStyle.Fill,AutoScroll=true,BackColor=Theme.Bg,Margin=Padding.Empty};main.Controls.Add(body,0,1);
            settings=Storage.Read<Preferences>("settings.json");
            ShowPage("Overview");
            Shown+=delegate { Run(false,true); timer.Start(); };
            timer.Tick+=delegate { Run(false,true); };
            FormClosing+=delegate(object sender,FormClosingEventArgs e) {
                if(busy && e.CloseReason==CloseReason.UserClosing) {
                    e.Cancel=true;
                    MessageBox.Show("Wait for the current operation to finish.");
                }
            };
            FormClosed+=delegate {timer.Dispose();};
        }
        private static Label LabelText(string text,float size,Color color,bool bold=false) {
            return new Label{Text=text,AutoSize=true,ForeColor=color,Font=Theme.Font(size,bold?FontStyle.Bold:FontStyle.Regular),BackColor=Color.Transparent};
        }
        private static Button MakeButton(string text,bool accent) {
            var b=new Button{Text=text,FlatStyle=FlatStyle.Flat,BackColor=accent?Theme.Red:Theme.Panel,ForeColor=Theme.Text,Font=Theme.Font(10,FontStyle.Bold),Cursor=Cursors.Hand,Height=40,Width=180,UseVisualStyleBackColor=false};
            b.FlatAppearance.BorderColor=accent?Theme.Red:Theme.Border;b.FlatAppearance.MouseOverBackColor=accent?Color.FromArgb(210,62,73):Color.FromArgb(43,45,52);return b;
        }
        
        FlowLayoutPanel stack;
        void Note(string value,bool title=false) {
            var label=LabelText(value,title?16:10,title?Theme.Text:Theme.Muted,title);
            label.MaximumSize=new Size(Math.Max(450,body.Width-52),0);
            label.Margin=new Padding(4,8,5,12);
            stack.Controls.Add(label);
        }
        void Command(string caption,Action handler,bool accent=false) {
            var button=MakeButton(caption,accent);
            button.Width=275;
            button.Enabled=!busy;
            button.Click+=delegate {try { handler(); } catch(Exception e) { MessageBox.Show(e.Message,"Ferrox"); }};
            stack.Controls.Add(button);
        }
        public void ShowPage(string name) {
            page=name;
            foreach(var item in navigation) item.Value.BackColor=item.Key==page?Theme.Red:Theme.Sidebar;
            if(stack!=null) stack.Dispose();
            stack=new FlowLayoutPanel {Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,AutoScroll=true};
            body.Controls.Add(stack);
            headerStatus.Text=busy?"WORKING":settings.Channel.ToUpperInvariant();
            Note(page,true);
            Note(status);
            if(page=="Overview" || page=="Hardware") {
                Note("GTX 570   /   Windows device status",true);
                Note(hardware);
                Command("Refresh hardware",delegate {Run(false,false);});
                Command("Driver updates",delegate { ShowPage("Drivers"); },true);
                Note("The Panel reports the Windows driver independently of the installed Panel version. Diagnostic packages restore the original driver after testing.");
            } else if(page=="Drivers") {
                Note("Panel 0.5.8-RC   /   "+settings.Channel,true);
                Command("Check for updates",delegate {Run(false,true);},true);
                if(latest!=null) {
                    if(Updates.Rank(latest.tag_name,settings.Channel)>Updates.Rank("v0.5.8-RC","Developer"))
                        Command("Verify and open setup",delegate {
                            if(MessageBox.Show("Open "+latest.tag_name+" setup? Diagnostic binding requires separate confirmation and may interrupt the GTX 570.","Ferrox",MessageBoxButtons.YesNo)==DialogResult.Yes)
                                Run(true,true);
                        });
                    Note(latest.tag_name+" release notes",true);
                    Note(latest.body??"No release notes supplied.");
                }
                Command("View GitHub Releases",delegate {Process.Start(Updates.Repo+"/releases");});
            } else if(page=="Recovery") {
                Note(hardware);
                Command("Verify after restart",delegate {Run(false,false);},true);
                Command("Open Windows restart options",delegate {Process.Start("ms-settings:windowsupdate-restartoptions");});
                Command("Open Device Manager",delegate {Process.Start(Path.Combine(Environment.SystemDirectory,"mmc.exe"),"devmgmt.msc");});
                Command("Open backups and logs",delegate {Process.Start(Directory.GetParent(Storage.Root).FullName);});
                Note("Setup backs up the original OEM driver before a diagnostic bind and attempts restoration. Check binding-record.txt and original-driver-backup in the matching Diagnostic folder. For manual recovery use the repository guide.");
                Command("Recovery guide",delegate {Process.Start(Updates.Repo+"/blob/main/docs/BRINGUP.md");});
            } else if(page=="History") {
                var path=Storage.FilePath("history.log");
                Note(File.Exists(path)?String.Join(Environment.NewLine,File.ReadLines(path).Reverse().Take(80)):"No update history.");
            } else {
                Note("Release channel",true);
                var channels=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=275,Enabled=!busy};
                channels.Items.AddRange(Updates.Channels);
                channels.SelectedItem=settings.Channel;
                channels.SelectedIndexChanged+=delegate {
                    settings.Channel=(string)channels.SelectedItem;
                    latest=null;
                    Save();
                };
                stack.Controls.Add(channels);
                Toggle("Automatically download verified updates",settings.Download,delegate(bool value){settings.Download=value;});
                Toggle("Check every six hours after Windows sign-in",settings.Background,delegate(bool value){settings.Background=value;});
                Note("Release signing key",true);
                string cert=Storage.FilePath("release.cer");
                Note(File.Exists(cert)?new X509Certificate2(cert).Thumbprint:"Awaiting the maintainer's public certificate. Check its fingerprint independently before importing.");
                Command("Import release certificate",delegate {
                    using(var picker=new OpenFileDialog{Filter="Public release key (*.cer)|*.cer"}) {
                        if(picker.ShowDialog()!=DialogResult.OK) return;
                        var key=new X509Certificate2(picker.FileName);
                        using(var rsa=key.GetRSAPublicKey())
                        using(var hash=SHA256.Create()) {
                            if(rsa==null || rsa.KeySize<2048) throw new CryptographicException("Expected an RSA release key.");
                            string fingerprint=BitConverter.ToString(hash.ComputeHash(key.RawData));
                            if(MessageBox.Show("Trust this release key for Ferrox updates only?\nSHA-256\n"+fingerprint,"Verify fingerprint",MessageBoxButtons.YesNo)!=DialogResult.Yes) return;
                            File.WriteAllBytes(cert,key.RawData);
                            Storage.Log("Release key selected "+fingerprint);
                            ShowPage(page);
                        }
                    }
                });
            }
        }
        void Toggle(string text,bool value,Action<bool> change) {
            var box=new CheckBox{Text=text,AutoSize=true,Checked=value,Enabled=!busy,Margin=new Padding(5,14,3,4)};
            box.CheckedChanged+=delegate {change(box.Checked);Save();};
            stack.Controls.Add(box);
        }
        void Save() {
            try {
                Storage.Write("settings.json",settings);
                Program.ConfigureWorker(settings.Background);
                status="Settings saved. Background checks use the current Windows account.";
            } catch(Exception e) {status=e.Message;}
            ShowPage(page);
        }
        async void Run(bool install,bool check) {
            if(busy) return;
            busy=true;
            var selected=latest;
            if(check && !install) latest=null;
            status=install?"Verifying update and waiting for Setup...":"Refreshing...";
            ShowPage(page);
            try {
                await Task.Run(delegate {
                    using(var guard=File.Open(Storage.FilePath("update.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)) {
                        hardware="Hardware unavailable";
                        var gpu=Adapter.Read();
                        hardware=gpu.ToString();
                        status=Storage.Reconcile(gpu);
                        if(status.Length>0 || !check) return;
                        latest=install?selected:Updates.Latest(settings.Channel);
                        status=Program.ProcessRelease(latest,settings,gpu,install);
                        if(install) hardware=Adapter.Read().ToString();
                    }
                });
            } catch(Exception e) { status=e.Message; }
            finally {
                busy=false;
                try {if(status.Length>0) Storage.Log(status);} catch(IOException) {}
                ShowPage(page);
            }
        }
    }

    internal static class Program {
        public static void ConfigureWorker(bool enabled) {
            using(var run=Registry.CurrentUser.CreateSubKey(@"Software\Microsoft\Windows\CurrentVersion\Run")) {
                if(enabled) run.SetValue("FerroxPanel","\""+Application.ExecutablePath+"\" --background");
                else run.DeleteValue("FerroxPanel",false);
            }
        }
        static void Background() {
            using(var mutex=new System.Threading.Mutex(false,@"Local\FerroxPanelUpdates")) {
                try {if(!mutex.WaitOne(0)) return;} catch(System.Threading.AbandonedMutexException) {}
                while(true) {
                    try {
                        var prefs=Storage.Read<Preferences>("settings.json");
                        if(!prefs.Background) return;
                        string active=Registry.GetValue(@"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run","FerroxPanel","") as string;
                        if(active!="\""+Application.ExecutablePath+"\" --background") return;
                        using(var guard=File.Open(Storage.FilePath("update.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)) {
                            var gpu=Adapter.Read();
                            string health=Storage.Reconcile(gpu);
                            Storage.Log(health.Length>0?health:ProcessRelease(Updates.Latest(prefs.Channel),prefs,gpu,false));
                        }
                    } catch(Exception e) { Storage.Log(e.Message); }
                    System.Threading.Thread.Sleep(TimeSpan.FromHours(6));
                }
            }
        }
        public static string ProcessRelease(Release release,Preferences prefs,Adapter gpu,bool install) {
            if(release==null) return "No packaged releases found on "+prefs.Channel+".";
            if(Updates.Rank(release.tag_name,prefs.Channel)<=Updates.Rank("v0.5.8-RC","Developer"))
                return "No newer Panel release on "+prefs.Channel+".";
            if(!install && !prefs.Download) return "Available: "+release.tag_name;
            var manifest=Updates.GetManifest(release,prefs.Channel,gpu);
            string path=Updates.Download(manifest);
            if(!install) return "Verified and downloaded "+manifest.Tag;
            var live=Adapter.Read();
            if(live.Id!=gpu.Id || live.Problem!=0 || String.IsNullOrEmpty(live.Inf))
                throw new InvalidOperationException("Target changed or unhealthy. Check Recovery.");
            using(var file=File.Open(path,FileMode.Open,FileAccess.Read,FileShare.Read)) {
                Updates.CheckFile(file,manifest);
                Storage.Write("pending.json",new Pending{Id=gpu.Id,Target=manifest.Driver,Previous=live.Inf,Tag=manifest.Tag});
                Storage.Log("Opening signed package "+manifest.Tag+" for "+gpu.Id+" from "+live.Inf);
                using(var setup=Process.Start(new ProcessStartInfo(path){UseShellExecute=false,WorkingDirectory=Storage.Root})) {
                    setup.WaitForExit();
                    if(setup.ExitCode!=0) Storage.Log("Setup exited with "+setup.ExitCode);
                }
            }
            return Storage.Reconcile(Adapter.Read());
        }
        static void Require(bool ok) {
            if(!ok) throw new InvalidOperationException("Panel regression test failed.");
        }
        static void Tests() {
            using(var key=new RSACng(2048)) {
                var request=new CertificateRequest("CN=Ferrox ephemeral test",key,HashAlgorithmName.SHA256,RSASignaturePadding.Pkcs1);
                using(var cert=request.CreateSelfSigned(DateTimeOffset.UtcNow.AddMinutes(-2),DateTimeOffset.UtcNow.AddMinutes(10))) {
                    byte[] data=Encoding.UTF8.GetBytes("{\"Tag\":\"v0.5.9\"}");
                    var signature=key.SignData(data,HashAlgorithmName.SHA256,RSASignaturePadding.Pkcs1);
                    Require(Updates.Verify(data,signature,cert).Tag=="v0.5.9");
                    signature[0]^=1;
                    try { Updates.Verify(data,signature,cert); Require(false); }
                    catch(CryptographicException) {}
                }
            }
            Storage.Write("settings.json",new Preferences{Channel="Developer"});
            Require(Storage.Read<Preferences>("settings.json").Channel=="Developer");
            Require(Adapter.Supported(@"PCI\VEN_10DE&DEV_1081&SUBSYS_12345678&REV_A1"));
            Require(!Adapter.Supported(@"PCI\VEN_1002&DEV_1081&"));
            Require(Updates.Rank("v0.5.8","Stable")>Updates.Rank("v0.5.8-rc","Developer"));
            Require(Updates.Rank("v0.5.9-lab","Stable")==null);
            Require(Updates.Rank("v0.5.9/../../","Stable")==null);
            var assets=new[]{"FerroxSetup.exe","ferrox.json","ferrox.sig"}.Select(n=>new Asset{name=n}).ToArray();
            var releases=new[]{new Release{tag_name="v0.6.0",assets=assets,draft=true},
                new Release{tag_name="v0.5.9",assets=assets},new Release{tag_name="v0.7.0-lab",assets=assets}};
            Require(Updates.Select(releases,"Stable")==releases[1]);
            var gpu=new Adapter{Id=@"PCI\VEN_10DE&DEV_1081&SUBSYS_12345678&REV_A1",Problem=14};
            var pending=new Pending{Id=gpu.Id,Previous="oem1.inf",Target="0.5.7.0"};
            Require(Storage.Health(pending,gpu).Contains("Restart"));
            gpu.Problem=0;gpu.Inf="oem1.inf";
            Require(Storage.Health(pending,gpu).Contains("Original"));
            gpu.Provider="Ferrox Project";gpu.Driver="0.5.7.0";
            Require(Storage.Health(pending,gpu).Contains("Ferrox started"));
            var m=new Manifest{Tag="v0.5.9",Channel="Stable",Device="1081",Driver="0.5.7.0",Size=3,
                Sha256="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"};
            Updates.Validate(m,m.Tag,m.Channel,gpu,19041);
            Updates.CheckFile(new MemoryStream(Encoding.ASCII.GetBytes("abc")),m);
            try { Updates.CheckFile(new MemoryStream(Encoding.ASCII.GetBytes("abd")),m); Require(false); }
            catch(InvalidDataException) {}
            m.Device="1086";
            try { Updates.Validate(m,m.Tag,m.Channel,gpu,19041); Require(false); }
            catch(InvalidDataException) {}
        }
        [STAThread]
        static int Main(string[] args) {
            try {
                bool test=args.Contains("--ui-test") || args.Contains("--self-test");
                if(test) Storage.Root=Path.Combine(Path.GetTempPath(),"Ferrox-"+Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(Storage.Root);
                if(test) {
                    try {
                        Tests();
                        if(args.Contains("--ui-test")) using(var window=new MainWindow())
                            foreach(string name in new[]{"Overview","Drivers","Hardware","Recovery","History","Settings"}) window.ShowPage(name);
                    } finally {Directory.Delete(Storage.Root,true);}
                    return 0;
                }
                ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
                if(args.Contains("--background")) {Background();return 0;}
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new MainWindow());
                return 0;
            } catch(Exception e) {
                Console.Error.WriteLine(e);
                if(args.Length==0) MessageBox.Show(e.Message,"Ferrox Panel");
                return 1;
            }
        }
    }
}

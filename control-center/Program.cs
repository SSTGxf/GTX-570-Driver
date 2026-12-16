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

[assembly: System.Reflection.AssemblyVersion("0.5.8.2")]
[assembly: System.Reflection.AssemblyInformationalVersion("0.5.8-RC.2")]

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
        public const string CurrentTag="v0.5.8-RC.2";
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
                Rank(tag,channel)<=Rank(Updates.CurrentTag,"Developer") ||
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
    internal sealed class Board : Control {
        public Board() { DoubleBuffered=true; AccessibleName="GTX 570 reference illustration"; }
        protected override void OnPaint(PaintEventArgs e) {
            var g=e.Graphics;
            g.SmoothingMode=System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            float scale=Math.Min(Width/680f,Height/290f);
            g.TranslateTransform((Width-scale*680)/2,(Height-scale*290)/2);
            g.ScaleTransform(scale,scale);
            g.FillRectangle(Brushes.Silver,12,30,20,238);
            g.FillRectangle(Brushes.Gray,4,42,36,8);
            g.FillRectangle(Brushes.Gray,4,214,36,8);
            g.FillRectangle(Brushes.DarkGoldenrod,114,230,260,28);
            for(int x=117;x<370;x+=6) g.DrawLine(Pens.Gold,x,242,x,256);
            using(var shroud=new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(32,26,620,218),
                Color.FromArgb(74,76,82),Color.FromArgb(12,13,15),90f)) {
                g.FillRectangle(shroud,32,26,620,218);
                g.DrawRectangle(Pens.DimGray,32,26,620,218);
            }
            g.FillRectangle(Brushes.Black,42,42,600,183);
            using(var red=new SolidBrush(Color.FromArgb(138,29,44))) {
                g.FillPolygon(red,new[]{new Point(42,56),new Point(462,56),new Point(353,214),new Point(42,214)});
                g.FillPolygon(Brushes.Black,new[]{new Point(42,62),new Point(430,62),new Point(343,202),new Point(42,202)});
                for(int i=0;i<6;i++) g.FillRectangle(red,55,178+i*5,275-i*18,2);
            }
            using(var logo=new Font("Segoe UI",34,FontStyle.Bold,GraphicsUnit.Pixel))
            using(var model=new Font("Segoe UI",43,FontStyle.Bold,GraphicsUnit.Pixel)) {
                g.DrawString("GEFORCE",logo,Brushes.Silver,62,72);
                g.DrawString("GTX 570",model,Brushes.White,60,110);
            }
            g.FillEllipse(Brushes.DimGray,431,34,201,201);
            g.FillEllipse(Brushes.Black,435,38,193,193);
            g.TranslateTransform(531,134);
            for(int i=0;i<34;i++) {
                g.FillPolygon(Brushes.DarkSlateGray,new[]{new Point(0,-38),new Point(20,-89),new Point(32,-83),new Point(6,-36)});
                g.DrawLine(Pens.Gray,0,-38,20,-89);
                g.RotateTransform(360f/34);
            }
            g.FillEllipse(Brushes.Black,-40,-40,80,80);
            g.DrawEllipse(Pens.Gray,-39,-39,78,78);
            g.DrawEllipse(Pens.DimGray,-30,-30,60,60);
        }
    }

    internal sealed class MainWindow : Form {
        readonly Dictionary<string,Button> navigation=new Dictionary<string,Button>();
        readonly Panel body=new Panel{Dock=DockStyle.Fill,AutoScroll=true};
        readonly Timer timer=new Timer{Interval=21600000};
        readonly Label channelLabel;
        Preferences settings;
        string page, feedback="", status="Ready", hardware="Reading Windows adapter status...";
        Release latest;
        Adapter adapter;
        bool busy;
        int width;
        const int Gap=16;

        static Label Caption(Control parent,string value,int x,int y,int w,int h,int size=14,bool bold=false,Color? color=null) {
            var label=new Label{Text=value,Bounds=new Rectangle(x,y,w,h),ForeColor=color??Theme.Text,
                BackColor=Color.Transparent,UseMnemonic=false,AutoEllipsis=true,
                Font=new Font("Segoe UI",size,bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel)};
            parent.Controls.Add(label);
            return label;
        }
        static Button ButtonFor(Control parent,string text,int x,int y,int w,Action action,bool primary=false) {
            var b=new Button{Bounds=new Rectangle(x,y,w,40),Text=text,Cursor=Cursors.Hand,
                Font=new Font("Segoe UI",13,FontStyle.Bold,GraphicsUnit.Pixel),FlatStyle=FlatStyle.Flat,
                BackColor=primary?Theme.Red:Color.FromArgb(42,44,52),ForeColor=Theme.Text};
            b.FlatAppearance.BorderColor=primary?Theme.Red:Color.FromArgb(65,68,79);
            b.Click+=delegate {try {action();} catch(Exception e) {MessageBox.Show(e.Message,"Ferrox");}};
            parent.Controls.Add(b);
            return b;
        }
        public MainWindow() {
            Text="Ferrox Control Center  |  v0.5.8-RC.2";
            StartPosition=FormStartPosition.CenterScreen;
            MinimumSize=new Size(920,630);
            ClientSize=new Size(1180,760);
            BackColor=Theme.Bg;
            ForeColor=Theme.Text;
            Font=Theme.Font(10);
            settings=Storage.Read<Preferences>("settings.json");
            var side=new Panel{Dock=DockStyle.Left,Width=208,BackColor=Theme.Sidebar};
            Controls.Add(body);
            Controls.Add(side);
            Caption(side,"FERROX",22,24,174,44,31,true);
            Caption(side,"CONTROL CENTER",24,69,170,22,12,true,Theme.Muted);
            string[] names={"Overview","Drivers","Hardware","Recovery","History","Settings"};
            string[] glyphs={"\uE80F","\uE896","\uE7F4","\uE72C","\uE81C","\uE713"};
            for(int i=0;i<names.Length;i++) {
                string name=names[i];
                var b=ButtonFor(side,name,12,118+i*51,184,delegate {ShowPage(name);});
                b.TextAlign=ContentAlignment.MiddleLeft;
                b.Padding=new Padding(41,0,0,0);
                b.FlatAppearance.BorderSize=0;
                var icon=Caption(b,glyphs[i],13,11,24,22);
                icon.Font=new Font("Segoe MDL2 Assets",16,GraphicsUnit.Pixel);
                icon.Click+=delegate {ShowPage(name);};
                navigation.Add(name,b);
            }
            var foot=new Panel{Dock=DockStyle.Bottom,Height=86};
            side.Controls.Add(foot);
            Caption(foot,"PANEL  /  RC.2",24,11,170,22,12,true);
            channelLabel=Caption(foot,"",24,36,170,25,13,false,Theme.Muted);
            ShowPage("Overview");
            body.SizeChanged+=delegate {
                if(!IsDisposed && WindowState!=FormWindowState.Minimized && Math.Abs(body.Width-72-width)>1) ShowPage(page);
            };
            Shown+=delegate {Run(false,true);timer.Start();};
            timer.Tick+=delegate {Run(false,true);};
            FormClosing+=delegate(object sender,FormClosingEventArgs e) {
                if(busy && e.CloseReason==CloseReason.UserClosing) {
                    e.Cancel=true;
                    MessageBox.Show("Wait for the current operation to finish.");
                }
            };
            FormClosed+=delegate {timer.Dispose();};
        }
        Panel Card(int x,int y,int w,int h) {
            var panel=new Panel{Bounds=new Rectangle(x+28,y,w,h),BackColor=Theme.Panel};
            panel.Paint+=delegate(object sender,PaintEventArgs e) {
                using(var border=new Pen(Theme.Border)) e.Graphics.DrawRectangle(border,0,0,w-1,h-1);
            };
            body.Controls.Add(panel);
            return panel;
        }
        void Command(Control parent,string text,int x,int y,int w,Action action,bool primary=false) {
            ButtonFor(parent,text,x,y,w,action,primary).Enabled=!busy;
        }
        void Stat(int index,string title,string value,Color? ink=null) {
            int w=(width-3*Gap)/4;
            var card=Card(index*(w+Gap),333,index==3?width-3*(w+Gap):w,98);
            Caption(card,title,16,17,card.Width-26,20,12,true,Theme.Muted);
            Caption(card,value,15,44,card.Width-22,38,w<185?16:20,true,ink);
        }
        void Tile(int x,int y,int w,string title,string description,string action,Action click,bool primary=false) {
            var card=Card(x,y,w,178);
            Caption(card,title,20,16,w-36,30,18,true);
            Caption(card,description,20,52,w-38,57,14,false,Theme.Muted);
            Command(card,action,20,117,Math.Min(w-40,232),click,primary);
        }
        string Health {
            get {return adapter==null?"Unavailable":adapter.Problem==0?"Started":adapter.Problem==14?"Restart required":"Code "+adapter.Problem;}
        }
        void Overview() {
            var hero=Card(0,104,width,213);
            int split=width*54/100;
            bool evga=adapter!=null && adapter.Id.ToUpperInvariant().Contains("SUBSYS_15723842");
            Caption(hero,"GRAPHICS ADAPTER   /   GF110",22,21,split,22,12,true,Theme.Muted);
            Caption(hero,adapter==null?"GTX 570":evga?"EVGA GTX 570 SC":"GeForce GTX 570",20,49,split,45,27,true);
            Caption(hero,adapter==null?hardware:adapter.Name,22,98,split-20,42,14,false,Theme.Muted);
            Command(hero,"View hardware",22,149,154,delegate {ShowPage("Hardware");});
            hero.Controls.Add(new Board{Bounds=new Rectangle(split,12,width-split-22,181)});
            Stat(0,"DEVICE STATUS",Health,adapter!=null && adapter.Problem==0?Theme.Green:Theme.Muted);
            Stat(1,"PROVIDER",adapter==null?"—":adapter.Provider);
            Stat(2,"DRIVER",adapter==null?"—":adapter.Driver);
            Stat(3,"ACTIVE INF",adapter==null?"—":adapter.Inf);
            int half=(width-Gap)/2;
            Tile(0,447,half,"Driver updates",status,"Open update center",delegate {ShowPage("Drivers");},true);
            Tile(half+Gap,447,width-half-Gap,"Recovery","Verify the active driver after a restart or find your original driver backup.","Open recovery",delegate {ShowPage("Recovery");});
        }
        void Recovery() {
            int half=(width-Gap)/2;
            var card=Card(0,104,width,147);
            Caption(card,"DEVICE HEALTH",20,17,width-44,22,12,true,Theme.Muted);
            Caption(card,Health,20,46,width-275,42,24,true,adapter!=null && adapter.Problem==0?Theme.Green:Theme.Text);
            Caption(card,adapter==null?hardware:adapter.Provider+"   /   "+adapter.Driver+"   /   "+adapter.Inf,20,95,width-42,38);
            Command(card,"Verify after restart",width-215,44,192,delegate {Run(false,false);},true);
            Tile(0,267,half,"Driver backup","Find binding-record.txt and original-driver-backup inside the matching Diagnostic folder.","Open backups and logs",OpenLogs);
            Tile(half+Gap,267,width-half-Gap,"Device Manager","Review the GTX 570 provider and device status before restoring the previous driver.","Open Device Manager",delegate {Process.Start(Path.Combine(Environment.SystemDirectory,"mmc.exe"),"devmgmt.msc");});
            Tile(0,461,half,"Restart options","Windows Code 14 means the driver change is waiting for a restart.","Windows restart options",delegate {Process.Start("ms-settings:windowsupdate-restartoptions");});
            Tile(half+Gap,461,width-half-Gap,"Restore a driver","Follow the Ferrox lab procedure if Setup could not verify the original driver.","Recovery guide",delegate {Process.Start(Updates.Repo+"/blob/main/docs/BRINGUP.md");});
        }
        static void OpenLogs() { Process.Start(Directory.GetParent(Storage.Root).FullName); }
        void Drivers() {
            var card=Card(0,104,width,197);
            Caption(card,"UPDATE CHANNEL    /    "+settings.Channel.ToUpperInvariant(),20,20,width-40,22,12,true,Theme.Muted);
            Caption(card,latest==null?"Ferrox Panel 0.5.8-RC.2":latest.tag_name,20,50,width-40,40,24,true);
            Caption(card,status,20,92,width-40,40,14,false,Theme.Muted);
            Command(card,"Check for updates",20,138,180,delegate {Run(false,true);},true);
            if(latest!=null && Updates.Rank(latest.tag_name,settings.Channel)>Updates.Rank(Updates.CurrentTag,"Developer"))
                Command(card,"Verify and open setup",212,138,205,delegate {
                    if(MessageBox.Show("Open "+latest.tag_name+" setup? Diagnostic binding requires separate confirmation.","Ferrox",MessageBoxButtons.YesNo)==DialogResult.Yes) Run(true,true);
                });
            Command(card,"GitHub Releases",width-185,138,165,delegate {Process.Start(Updates.Repo+"/releases");});
            var notes=Card(0,317,width,278);
            Caption(notes,"Release notes",20,18,width-40,32,19,true);
            ReadOnlyText(notes,latest==null?"Choose Developer in Settings for RC updates. Signed releases appear here when available.":latest.body??"No release notes supplied.");
        }
        static void ReadOnlyText(Panel card,string value) {
            card.Controls.Add(new TextBox{Text=value,Multiline=true,ReadOnly=true,BorderStyle=BorderStyle.None,
                Bounds=new Rectangle(20,58,card.Width-40,card.Height-74),ForeColor=Theme.Muted,
                BackColor=Theme.Panel,ScrollBars=ScrollBars.Vertical});
        }
        void Hardware() {
            var card=Card(0,104,width,403);
            Caption(card,"Windows adapter details",20,20,width-40,32,19,true);
            if(adapter!=null) {
                string[] labels={"Device","Provider","Driver version","Published INF","Device status","PCI instance"};
                string[] values={adapter.Name,adapter.Provider,adapter.Driver,adapter.Inf,Health,adapter.Id};
                for(int i=0;i<labels.Length;i++) {
                    Caption(card,labels[i],20,74+i*43,163,29,14,false,Theme.Muted);
                    Caption(card,values[i],185,74+i*43,width-203,42,14,true);
                }
            } else Caption(card,hardware,20,75,width-40,90);
            Command(card,"Refresh hardware",20,344,185,delegate {Run(false,false);},true);
        }
        void Settings() {
            var card=Card(0,104,width,230);
            Caption(card,"Update preferences",20,20,width-40,30,19,true);
            Caption(card,"Release channel",20,70,185,28);
            var channels=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Bounds=new Rectangle(210,65,212,30),Enabled=!busy};
            channels.Items.AddRange(Updates.Channels);
            channels.SelectedItem=settings.Channel;
            channels.SelectedIndexChanged+=delegate {
                settings.Channel=(string)channels.SelectedItem;
                latest=null;
                Save();
            };
            card.Controls.Add(channels);
            Toggle(card,116,"Automatically download verified updates",settings.Download,delegate(bool value){settings.Download=value;});
            Toggle(card,162,"Check every six hours after Windows sign-in",settings.Background,delegate(bool value){settings.Background=value;});
            var keyCard=Card(0,350,width,184);
            Caption(keyCard,"Release signing key",20,19,width-40,33,19,true);
            string cert=Storage.FilePath("release.cer");
            Caption(keyCard,File.Exists(cert)?new X509Certificate2(cert).Thumbprint:"Verify the public certificate fingerprint with the maintainer before importing.",20,61,width-40,50,14,false,Theme.Muted);
            Command(keyCard,"Import release certificate",20,122,230,delegate {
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
        public void ShowPage(string name) {
            page=name;
            body.SuspendLayout();
            body.AutoScrollPosition=Point.Empty;
            while(body.Controls.Count>0) body.Controls[0].Dispose();
            width=Math.Max(610,body.Width-72);
            foreach(var item in navigation) item.Value.BackColor=item.Key==page?Theme.Red:Theme.Sidebar;
            channelLabel.Text=settings.Channel+" channel";
            Caption(body,"FERROX    /    GTX 570",30,23,width-185,22,12,true,Theme.Muted);
            Caption(body,page,27,48,width-185,47,30,true);
            Caption(body,busy?"WORKING":settings.Channel.ToUpperInvariant(),width-172,24,199,24,12,true,Theme.Muted).TextAlign=ContentAlignment.TopRight;
            if(page=="Overview") Overview();
            else if(page=="Recovery") Recovery();
            else if(page=="Drivers") Drivers();
            else if(page=="Hardware") Hardware();
            else if(page=="Settings") Settings();
            else {
                var history=Card(0,104,width,Math.Max(355,body.Height-145));
                Caption(history,"Update activity",20,18,width-40,32,19,true);
                var path=Storage.FilePath("history.log");
                ReadOnlyText(history,File.Exists(path)?String.Join(Environment.NewLine,File.ReadLines(path).Reverse().Take(100)):"No update history.");
            }
            if(page!="Drivers" && page!="Overview" && page!="History" && feedback.Length>0) {
                int bottom=body.Controls.Cast<Control>().Max(c=>c.Bottom);
                Caption(body,feedback,30,bottom+14,width,54,14,false,Theme.Muted);
            }
            body.ResumeLayout(true);
        }
        void Toggle(Panel card,int y,string text,bool value,Action<bool> change) {
            var box=new CheckBox{Text=text,AutoSize=true,Checked=value,Enabled=!busy,Location=new Point(20,y)};
            box.CheckedChanged+=delegate {change(box.Checked);Save();};
            card.Controls.Add(box);
        }
        void Save() {
            try {
                Storage.Write("settings.json",settings);
                Program.ConfigureWorker(settings.Background);
                feedback="Settings saved. Background checks use the current Windows account.";status="Ready to check "+settings.Channel+".";
            } catch(Exception e) {feedback=e.Message;}
            ShowPage(page);
        }
        async void Run(bool install,bool check) {
            if(busy) return;
            busy=true;
            var selected=latest;
            if(check && !install) latest=null;
            feedback="";
            status=install?"Verifying update and waiting for Setup...":"Refreshing...";
            ShowPage(page);
            try {
                await Task.Run(delegate {
                    using(var guard=File.Open(Storage.FilePath("update.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)) {
                        adapter=null;
                        hardware="Hardware unavailable";
                        var gpu=Adapter.Read();
                        adapter=gpu;
                        hardware=gpu.ToString();
                        status=Storage.Reconcile(gpu);
                        if(status.Length>0) return;
                        if(!check) {status="Windows device status refreshed.";return;}
                        latest=install?selected:Updates.Latest(settings.Channel);
                        status=Program.ProcessRelease(latest,settings,gpu,install);
                        if(install) {adapter=Adapter.Read();hardware=adapter.ToString();}
                    }
                });
            } catch(Exception e) { status=e.Message; }
            finally {
                busy=false;
                if(!check || install || adapter==null || File.Exists(Storage.FilePath("pending.json"))) feedback=status;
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
            if(Updates.Rank(release.tag_name,prefs.Channel)<=Updates.Rank(Updates.CurrentTag,"Developer"))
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
            Require(Updates.Rank(Updates.CurrentTag,"Developer")>Updates.Rank("v0.5.8-RC","Developer"));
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

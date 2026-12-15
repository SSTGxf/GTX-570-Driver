using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Windows.Forms;

namespace Ferrox.ControlCenter {
    // UI-only state. No network, elevation, PnP, device I/O or driver installation.
    internal sealed class PreviewState {
        public string Installed = "0.5.6";
        public string Channel = "Preview";
        public string Previous = "";
        public bool Busy, Telemetry = true;
        public int Progress;
        public string Status = "Ready to check for a demo update";
        public string Available { get { return Channel == "Stable" ? "0.5.6" : Channel == "Beta" ? "0.5.7-beta" : "0.5.7-preview"; } }
        public bool CanUpdate { get { return !Busy && Installed != Available && Channel != "Stable"; } }
        public bool CanRollback { get { return !Busy && Previous.Length != 0; } }
        private string target = "";
        public void Check() { if(!Busy) Status = CanUpdate ? "Demo update available: " + Available : "No newer demo version in this channel"; }
        public bool Begin() {
            if(!CanUpdate)return false;
            target=Available; Progress=0; Busy=true; Status="Simulating package verification"; return true;
        }
        public void Tick() {
            if(!Busy)return;
            Progress=Math.Min(100,Progress+5);
            Status=Progress<30?"Simulating download":Progress<60?"Simulating signature verification":Progress<90?"Simulating driver staging":"Simulating startup checks";
            if(Progress==100){Previous=Installed;Installed=target;Busy=false;Status="Demo update completed. No driver was changed.";}
        }
        public bool Cancel() { if(!Busy)return false;Busy=false;Progress=0;Status="Demo update cancelled. No driver was changed.";return true; }
        public bool Rollback() { if(!CanRollback)return false;Installed=Previous;Previous="";Progress=0;Status="Demo rollback completed. No driver was changed.";return true; }
        public bool SetChannel(string c) { if(Busy || (c!="Stable"&&c!="Beta"&&c!="Preview"))return false;Channel=c;Check();return true; }
    }
    internal static class Theme {
        public static readonly Color Bg=Color.FromArgb(18,19,22), Sidebar=Color.FromArgb(23,24,28), Panel=Color.FromArgb(30,32,37), Border=Color.FromArgb(49,51,57),
            Text=Color.FromArgb(242,242,246), Muted=Color.FromArgb(158,163,176), Red=Color.FromArgb(184,51,62), Green=Color.FromArgb(104,199,153);
        public static Font Font(float n,FontStyle style=FontStyle.Regular) {return new Font("Segoe UI",n,style);}
    }
    internal sealed class Sparkline : Control {
        private readonly List<float> data=new List<float>();
        public float Maximum=100;
        public Color Ink=Theme.Red;
        public Sparkline() { DoubleBuffered=true; BackColor=Theme.Panel; for(int i=0;i<45;i++)data.Add(25); }
        public void Add(float x) {data.Add(x);if(data.Count>45)data.RemoveAt(0);Invalidate();}
        protected override void OnPaint(PaintEventArgs e) {
            base.OnPaint(e);var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
            if(Width<12||Height<12)return;
            var box=new RectangleF(3,5,Width-7,Height-10);
            using(var grid=new Pen(Theme.Border))for(int i=0;i<4;i++) {float y=box.Top+i*box.Height/3;g.DrawLine(grid,box.Left,y,box.Right,y);}
            var points=new PointF[data.Count];
            for(int i=0;i<data.Count;i++)points[i]=new PointF(box.Left+i*box.Width/(data.Count-1),box.Bottom-Math.Max(0,Math.Min(1,data[i]/Maximum))*box.Height);
            using(var path=new GraphicsPath()) {path.AddLines(points);path.AddLine(points[points.Length-1],new PointF(box.Right,box.Bottom));path.AddLine(new PointF(box.Right,box.Bottom),new PointF(box.Left,box.Bottom));path.CloseFigure();
                using(var shade=new SolidBrush(Color.FromArgb(32,Ink)))g.FillPath(shade,path);}
            using(var pen=new Pen(Ink,2))g.DrawLines(pen,points);
        }
    }
    internal sealed class MainWindow : Form {
        private readonly PreviewState state=new PreviewState();
        private readonly Timer timer=new Timer();
        private readonly Random rng=new Random(570);
        private readonly Dictionary<string,Button> navigation=new Dictionary<string,Button>();
        private readonly List<Label> metricLabels=new List<Label>();
        private readonly List<Sparkline> graphs=new List<Sparkline>();
        private readonly List<string> log=new List<string>();
        private readonly Panel body;
        private readonly Label headerStatus;
        private Label updateStatus, installedLabel, availableLabel;
        private ProgressBar progress;
        private Button update,rollback,check,cancel;
        private ComboBox channelBox;
        private Form overlay;
        private Label overlayText;
        private int temp=46,load=12,vram=310,clock=732;
        public MainWindow() {
            Text="Ferrox Control Center | UI Preview";ClientSize=new Size(1180,760);MinimumSize=new Size(1080,700);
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
            foreach(string name in new[]{"Overview","Drivers","Performance","Hardware","Diagnostics","Settings"}) {
                var b=MakeButton(name,false);b.Width=184;b.Height=45;b.TextAlign=ContentAlignment.MiddleLeft;b.Padding=new Padding(13,0,0,0);b.Margin=new Padding(0,0,0,5);
                string selected=name;b.Click+=delegate{ShowPage(selected);};navigation.Add(name,b);nav.Controls.Add(b);
            }
            side.Controls.Add(nav,0,1);
            var foot=new Panel {Dock=DockStyle.Fill};var tag=LabelText("UI PROTOTYPE",10,Theme.Green,true);tag.Location=new Point(4,8);foot.Controls.Add(tag);
            var desc=LabelText("No driver access",9,Theme.Muted);desc.Location=new Point(4,35);foot.Controls.Add(desc);side.Controls.Add(foot,0,2);
            var main=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=2,Margin=Padding.Empty,Padding=new Padding(26,20,26,18)};
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,48));main.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.Controls.Add(main,1,0);
            var header=new Panel{Dock=DockStyle.Fill};var context=LabelText("SYSTEM  /  GTX 570",10,Theme.Muted,true);context.Location=new Point(0,8);header.Controls.Add(context);
            headerStatus=LabelText("DEMO MODE",10,Theme.Green,true);headerStatus.Dock=DockStyle.Right;headerStatus.TextAlign=ContentAlignment.TopRight;headerStatus.Padding=new Padding(0,8,0,0);header.Controls.Add(headerStatus);main.Controls.Add(header,0,0);
            body=new Panel{Dock=DockStyle.Fill,AutoScroll=true,BackColor=Theme.Bg,Margin=Padding.Empty};main.Controls.Add(body,0,1);
            Record("Control Center preview started. No device access.");
            ShowPage("Overview");timer.Interval=350;timer.Tick+=delegate{OnTick();};timer.Start();
            FormClosed+=delegate{timer.Stop();timer.Dispose();if(overlay!=null)overlay.Close();};
        }
        private static Label LabelText(string text,float size,Color color,bool bold=false) {
            return new Label{Text=text,AutoSize=true,ForeColor=color,Font=Theme.Font(size,bold?FontStyle.Bold:FontStyle.Regular),BackColor=Color.Transparent};
        }
        private static Button MakeButton(string text,bool accent) {
            var b=new Button{Text=text,FlatStyle=FlatStyle.Flat,BackColor=accent?Theme.Red:Theme.Panel,ForeColor=Theme.Text,Font=Theme.Font(10,FontStyle.Bold),Cursor=Cursors.Hand,Height=40,Width=180,UseVisualStyleBackColor=false};
            b.FlatAppearance.BorderColor=accent?Theme.Red:Theme.Border;b.FlatAppearance.MouseOverBackColor=accent?Color.FromArgb(210,62,73):Color.FromArgb(43,45,52);return b;
        }
        private static TableLayoutPanel Stack() { return new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,ColumnCount=1,Padding=new Padding(0,0,8,0),Margin=Padding.Empty}; }
        private static void Add(TableLayoutPanel root,Control c,int height) {
            int row=root.RowCount++;root.RowStyles.Add(new RowStyle(SizeType.Absolute,height));c.Dock=DockStyle.Fill;c.Margin=new Padding(0,0,0,12);root.Controls.Add(c,0,row);
        }
        private static Panel Card() {return new Panel{BackColor=Theme.Panel,Padding=new Padding(18),Margin=new Padding(0,0,0,10)};}
        private static Label At(Panel p,string text,float size,Color color,int x,int y,bool bold=false) {var l=LabelText(text,size,color,bold);l.Location=new Point(x,y);p.Controls.Add(l);return l;}
        private static Button Action(Panel p,string text,int x,int y,int width,Action handler,bool accent=false) {var b=MakeButton(text,accent);b.Location=new Point(x,y);b.Width=width;b.Click+=delegate{handler();};p.Controls.Add(b);return b;}
        private void Record(string s){log.Add(DateTime.Now.ToString("HH:mm:ss")+"  "+s);}
        private void ShowPage(string name) {
            body.SuspendLayout();while(body.Controls.Count>0)body.Controls[0].Dispose();
            metricLabels.Clear();graphs.Clear();updateStatus=installedLabel=availableLabel=null;progress=null;update=rollback=check=cancel=null;channelBox=null;
            foreach(var kv in navigation){kv.Value.BackColor=kv.Key==name?Theme.Red:Theme.Sidebar;kv.Value.FlatAppearance.BorderColor=kv.Key==name?Theme.Red:Theme.Sidebar;}
            var root=Stack();body.Controls.Add(root);
            var heading=new Panel();At(heading,name,28,Theme.Text,0,0,true);
            At(heading,Subtitle(name),10,Theme.Muted,2,52);Add(root,heading,90);
            if(name=="Overview"){Overview(root);}
            else if(name=="Drivers"){Drivers(root);}
            else if(name=="Performance"){Performance(root);}
            else if(name=="Hardware"){Hardware(root);}
            else if(name=="Diagnostics"){Diagnostics(root);}
            else Settings(root);
            body.ResumeLayout();RefreshState();
        }
        private static string Subtitle(string p) {
            switch(p){case "Overview":return "Your GPU at a glance. All values below are simulated.";
                case "Drivers":return "Preview the Ferrox update and recovery experience.";
                case "Performance":return "Explore simulated hardware telemetry and the overlay.";
                case "Hardware":return "Reference hardware profile, not a detected device.";
                case "Diagnostics":return "Review local prototype activity and export a demo report.";
                default:return "Customize the prototype experience.";}
        }
        private void Overview(TableLayoutPanel root) {
            var hero=Card();At(hero,"NVIDIA GeForce GTX 570",22,Theme.Text,18,18,true);
            At(hero,"FERMI  /  GF110  /  REFERENCE PROFILE",10,Theme.Muted,20,66,true);
            installedLabel=At(hero,"Demo driver 0.5.6",11,Theme.Green,20,106,true);
            var b=Action(hero,"Manage drivers",0,101,175,delegate{ShowPage("Drivers");},true);b.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            hero.Resize+=delegate{b.Left=Math.Max(300,hero.ClientSize.Width-b.Width-20);};Add(root,hero,174);
            Add(root,MetricRow(),150);
            var panel=Card();At(panel,"Driver updates",16,Theme.Text,18,15,true);
            availableLabel=At(panel,"",11,Theme.Muted,20,55);updateStatus=At(panel,"",10,Theme.Muted,20,87);
            Action(panel,"Open update center",20,122,205,delegate{ShowPage("Drivers");},true);Add(root,panel,184);
        }
        private TableLayoutPanel MetricRow() {
            var row=new TableLayoutPanel{ColumnCount=4,RowCount=1,Margin=Padding.Empty,Padding=Padding.Empty};
            for(int i=0;i<4;i++)row.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,25));
            string[] labels={"GPU TEMP","GPU LOAD","VRAM USED","CORE CLOCK"};
            for(int i=0;i<4;i++) {
                var c=Card();c.Margin=new Padding(0,0,i==3?0:10,0);
                At(c,labels[i],9,Theme.Muted,12,13,true);metricLabels.Add(At(c,"--",19,Theme.Text,12,37,true));At(c,"SIMULATED",8,Theme.Muted,12,84);row.Controls.Add(c,i,0);
            }
            return row;
        }
        private void Drivers(TableLayoutPanel root) {
            var c=Card();At(c,"Driver update center",17,Theme.Text,18,15,true);
            installedLabel=At(c,"",11,Theme.Text,20,54);availableLabel=At(c,"",11,Theme.Green,20,83);
            updateStatus=At(c,"",10,Theme.Muted,20,113);
            progress=new ProgressBar{Location=new Point(20,145),Height=13,Width=500,Maximum=100,Style=ProgressBarStyle.Continuous,Anchor=AnchorStyles.Top|AnchorStyles.Left};c.Controls.Add(progress);var bar=progress;c.Resize+=delegate{bar.Width=Math.Max(100,c.ClientSize.Width-40);};
            check=Action(c,"Check for updates",20,180,170,delegate{state.Check();Record(state.Status);RefreshState();});
            update=Action(c,"Simulate update",200,180,170,delegate{if(state.Begin())Record("Demo update started.");RefreshState();},true);
            cancel=Action(c,"Cancel",380,180,105,delegate{if(state.Cancel())Record(state.Status);RefreshState();});
            rollback=Action(c,"Rollback demo",495,180,150,delegate{if(state.Rollback())Record(state.Status);RefreshState();});
            At(c,"Preview only. No downloads, signature changes or driver installation.",9,Theme.Muted,20,238);
            Add(root,c,282);
            var notes=Card();At(notes,"Release notes  /  preview",15,Theme.Text,18,15,true);
            At(notes,"0.5.6  |  PCIe link evidence and baseline collection",11,Theme.Text,20,57);
            At(notes,"0.5.7  |  Placeholder for future hardware and update features",11,Theme.Muted,20,89);
            At(notes,"The demo version is not a published release.",9,Theme.Muted,20,124);Add(root,notes,169);
        }
        private void Performance(TableLayoutPanel root) {
            Add(root,MetricRow(),140);
            var c=Card();At(c,"GPU activity  /  simulated",15,Theme.Text,18,13,true);
            var graph=new Sparkline{Location=new Point(20,50),Size=new Size(620,112),Anchor=AnchorStyles.Top|AnchorStyles.Left};graphs.Add(graph);c.Controls.Add(graph);c.Resize+=delegate{graph.Width=Math.Max(100,c.ClientSize.Width-40);};
            Add(root,c,195);
            var o=Card();At(o,"Overlay preview",15,Theme.Text,18,13,true);
            At(o,"Floating telemetry window. No game injection or real GPU counters.",10,Theme.Muted,20,50);
            Action(o,"Toggle overlay",20,83,165,ToggleOverlay,true);Add(root,o,148);
        }
        private void Hardware(TableLayoutPanel root) {
            var c=Card();At(c,"Reference board configuration",17,Theme.Text,18,15,true);
            string[] items={"Architecture                 Fermi / GF110","Memory                         1280 MiB GDDR5 (reference)","PCIe interface               Gen 2 x16 (maximum reference)","Driver status                 Not queried","Live clock / sensors      Not connected"};
            for(int i=0;i<items.Length;i++)At(c,items[i],11,Theme.Text,20,60+i*38);
            Add(root,c,273);
            var note=Card();At(note,"Hardware integration",15,Theme.Text,18,15,true);
            At(note,"Future Ferrox telemetry will replace the simulated readings.",10,Theme.Muted,20,55);
            At(note,"No PCI, MMIO or NVIDIA API calls are made in this prototype.",10,Theme.Muted,20,84);Add(root,note,132);
        }
        private void Diagnostics(TableLayoutPanel root) {
            var c=Card();At(c,"Activity log",16,Theme.Text,18,15,true);
            var box=new TextBox{Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,BackColor=Theme.Bg,ForeColor=Theme.Text,BorderStyle=BorderStyle.FixedSingle,Font=new Font("Consolas",10),Location=new Point(20,55),Size=new Size(620,200),Anchor=AnchorStyles.Top|AnchorStyles.Left,Text=string.Join(Environment.NewLine,log.ToArray())};
            c.Controls.Add(box);c.Resize+=delegate{box.Width=Math.Max(100,c.ClientSize.Width-40);};Action(c,"Refresh",20,273,130,delegate{box.Text=string.Join(Environment.NewLine,log.ToArray());});
            Action(c,"Export demo log",160,273,165,delegate{
                using(var dialog=new SaveFileDialog{FileName="ferrox-preview-log.txt",Filter="Text file (*.txt)|*.txt"})if(dialog.ShowDialog(this)==DialogResult.OK) {
                    try {File.WriteAllLines(dialog.FileName,log.ToArray());Record("Demo log exported.");box.Text=string.Join(Environment.NewLine,log.ToArray());}
                    catch(IOException e){MessageBox.Show(this,e.Message,"Export failed");}
                    catch(UnauthorizedAccessException e){MessageBox.Show(this,e.Message,"Export failed");}
                }
            },true);Add(root,c,340);
        }
        private void Settings(TableLayoutPanel root) {
            var c=Card();At(c,"Update preferences",16,Theme.Text,18,15,true);At(c,"Demo release channel",11,Theme.Muted,20,60);
            channelBox=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Location=new Point(20,92),Width=220,BackColor=Theme.Bg,ForeColor=Theme.Text,FlatStyle=FlatStyle.Flat};channelBox.Items.AddRange(new object[]{"Stable","Beta","Preview"});channelBox.SelectedItem=state.Channel;c.Controls.Add(channelBox);
            channelBox.SelectedIndexChanged+=delegate{if(state.SetChannel((string)channelBox.SelectedItem))Record("Demo channel: "+state.Channel);RefreshState();};
            At(c,"These choices affect the local demonstration only.",10,Theme.Muted,20,134);Add(root,c,190);
            var t=Card();At(t,"Telemetry preview",16,Theme.Text,18,15,true);
            var enabled=new CheckBox{Text="Animate simulated telemetry",Checked=state.Telemetry,AutoSize=true,Location=new Point(20,65),ForeColor=Theme.Text};enabled.CheckedChanged+=delegate{state.Telemetry=enabled.Checked;Record("Demo telemetry "+(state.Telemetry?"enabled":"paused"));RefreshState();};t.Controls.Add(enabled);
            Action(t,"Toggle overlay",20,105,170,ToggleOverlay);Add(root,t,173);
        }
        private void ToggleOverlay() {
            if(overlay!=null){overlay.Close();return;}
            overlay=new Form{Text="Ferrox Overlay - DEMO",Size=new Size(320,170),FormBorderStyle=FormBorderStyle.FixedToolWindow,BackColor=Theme.Panel,ForeColor=Theme.Text,TopMost=true,StartPosition=FormStartPosition.CenterParent};
            overlayText=LabelText("",11,Theme.Text,true);overlayText.Location=new Point(14,14);overlay.Controls.Add(overlayText);
            overlay.FormClosed+=delegate{overlay=null;overlayText=null;};overlay.Show(this);RefreshState();
        }
        private void OnTick() {
            bool was=state.Busy;state.Tick();if(was&&!state.Busy)Record(state.Status);
            if(state.Telemetry){temp=Math.Max(40,Math.Min(79,temp+rng.Next(-2,3)));load=Math.Max(5,Math.Min(99,load+rng.Next(-12,13)));vram=Math.Max(160,Math.Min(1280,vram+rng.Next(-30,31)));clock=load>50?732:405;
                foreach(var g in graphs)g.Add(load);}
            RefreshState();
        }
        private void RefreshState() {
            headerStatus.Text=state.Busy?"DEMO UPDATE RUNNING":"DEMO MODE";
            if(installedLabel!=null)installedLabel.Text="Demo installed: "+state.Installed;
            if(availableLabel!=null)availableLabel.Text="Demo channel: "+state.Channel+"  |  Available: "+state.Available;
            if(updateStatus!=null)updateStatus.Text=state.Status;
            if(progress!=null)progress.Value=state.Progress;
            if(update!=null)update.Enabled=state.CanUpdate;
            if(rollback!=null)rollback.Enabled=state.CanRollback;
            if(check!=null)check.Enabled=!state.Busy;
            if(cancel!=null)cancel.Enabled=state.Busy;
            if(channelBox!=null)channelBox.Enabled=!state.Busy;
            string[] values={temp+" C",load+"%",vram+" MiB",clock+" MHz"};
            for(int i=0;i<metricLabels.Count;i++)metricLabels[i].Text=values[i];
            if(overlayText!=null)overlayText.Text="FERROX  /  SIMULATED\n\nGPU   "+values[1]+"     TEMP   "+values[0]+"\nVRAM  "+values[2]+"\nCLOCK  "+values[3];
        }
        internal void ExercisePages() {foreach(string p in new[]{"Overview","Drivers","Performance","Hardware","Diagnostics","Settings","Overview"})ShowPage(p);}
    }
    internal static class Program {
        private static bool SelfTest() {
            var s=new PreviewState();s.Check();if(!s.CanUpdate||!s.Begin()||s.SetChannel("Beta")||s.Rollback())return false;
            for(int i=0;i<10;i++)s.Tick();if(!s.Cancel()||s.Installed!="0.5.6"||s.Progress!=0)return false;
            if(!s.Begin())return false;for(int i=0;i<20;i++)s.Tick();
            if(s.Busy||s.Progress!=100||s.Installed!="0.5.7-preview"||s.CanUpdate||!s.CanRollback)return false;
            if(!s.Rollback()||s.Installed!="0.5.6"||s.CanRollback)return false;
            if(!s.SetChannel("Stable")||s.CanUpdate||s.Begin()||s.SetChannel("invalid"))return false;
            return s.SetChannel("Beta")&&s.CanUpdate;
        }
        [STAThread] private static int Main(string[] args) {
            if(args.Length==1&&args[0]=="--self-test")return SelfTest()?0:1;
            if(args.Length!=0&&!(args.Length==1&&args[0]=="--ui-test"))return 2;
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            using(var form=new MainWindow()) {
                if(args.Length==1){form.ExercisePages();return 0;}
                Application.Run(form);
            }
            return 0;
        }
    }
}

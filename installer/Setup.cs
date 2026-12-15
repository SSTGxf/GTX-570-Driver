using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Windows.Forms;
using System.Drawing;
using System.Collections.Generic;

internal static class Setup {
    private static readonly string[] Names = {
        "package/Ferrox.inf", "package/Ferrox.sys", "package/Ferrox.cat",
        "Ferrox.cer", "ferrox-monitor.exe", "BRINGUP.md", "commit.txt", "hashes.txt"
    };
    private static Assembly Self { get { return Assembly.GetExecutingAssembly(); } }
    private static Stream Open(string name) {
        Stream s = Self.GetManifestResourceStream("payload/" + name);
        if (s == null || s.Length == 0) throw new InvalidDataException("Missing payload: " + name);
        return s;
    }
    private static string Digest(Stream s) {
        using (SHA256 sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(s)).Replace("-", "");
    }
    private static void Check() {
        var expected = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        using (var reader = new StreamReader(Open("hashes.txt"))) {
            string line;
            while ((line = reader.ReadLine()) != null) {
                var p = line.Split(new char[]{' ', '\t'}, StringSplitOptions.RemoveEmptyEntries);
                if (p.Length == 2 && p[0].Length == 64) expected.Add(p[1],p[0]);
            }
        }
        foreach (string name in Names) using (Stream s = Open(name)) {
            if (name == "hashes.txt") continue;
            string hash;
            if (!expected.TryGetValue(Path.GetFileName(name),out hash) ||
                !String.Equals(hash,Digest(s),StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Payload checksum mismatch: " + name);
        }
    }
    private static string Extract() {
        Check();
        string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "Ferrox", "Diagnostic-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        try {
            foreach (string name in Names) {
                string path = Path.Combine(root,name.Replace('/',Path.DirectorySeparatorChar));
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                using (Stream s = Open(name))
                using (FileStream f = new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None))
                    s.CopyTo(f);
                if (name != "hashes.txt") {
                    using (Stream a = Open(name))
                    using (Stream b = File.OpenRead(path))
                        if (Digest(a) != Digest(b)) throw new IOException("Extract verification failed: " + name);
                }
            }
            return root;
        } catch {
            try { Directory.Delete(root,true); } catch { }
            throw;
        }
    }
    [STAThread]
    private static int Main(string[] args) {
        if (args.Length == 1 && args[0] == "--self-test") {
            string test = null;
            try { test = Extract(); return 0; }
            catch { return 1; }
            finally { if(test != null) Directory.Delete(test,true); }
        }
        if (args.Length != 0) return 2;
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        var form = new Form { Text = "Ferrox v0.5.3 | Diagnostic Setup", ClientSize = new Size(530,310),
            FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, StartPosition = FormStartPosition.CenterScreen };
        var title = new Label { Text = "FERROX", Font = new Font("Segoe UI",23,FontStyle.Bold), AutoSize = true, Location = new Point(22,16) };
        var description = new Label { Location = new Point(25,70), Size = new Size(480,115), Font = new Font("Segoe UI",10),
            Text = "Install the diagnostic package and monitor utility into your local application folder.\r\n\r\nThis is NOT a working display driver. Driver start intentionally fails. Setup never binds the GPU, imports certificates, changes boot security or restarts Windows." };
        var install = new Button { Text = "Install package", Location = new Point(25,195), Size = new Size(145,37) };
        var stage = new Button { Text = "Stage driver (lab only)", Location = new Point(180,195), Size = new Size(170,37), Enabled = false };
        var open = new Button { Text = "Open folder", Location = new Point(360,195), Size = new Size(140,37), Enabled = false };
        var status = new Label { Location = new Point(25,245), Size = new Size(480,48), Text = "Ready. No driver changes have been made." };
        string folder = null;
        install.Click += delegate {
            try {
                folder = Extract(); install.Enabled = false; stage.Enabled = true; open.Enabled = true;
                status.Text = "Package installed locally. No driver has been bound.";
            } catch(Exception e) { MessageBox.Show(form,e.Message,"Setup failed",MessageBoxButtons.OK,MessageBoxIcon.Error); }
        };
        open.Click += delegate { try { Process.Start("explorer.exe", "\"" + folder + "\""); } catch(Exception e) { MessageBox.Show(form,e.Message); } };
        stage.Click += delegate {
            if(MessageBox.Show(form,"Only proceed in a separately approved isolated Windows lab with a debugger, backup, recovery media and existing test trust. The package is diagnostic and will fail to start if bound. Staging adds it to the driver store but does not bind it. Continue?", "Confirm lab staging",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes) return;
            try {
                // Do not change certificate or boot policy; Windows enforces driver trust.
                string inf = Path.Combine(folder,"package","Ferrox.inf");
                foreach(string n in new[]{"Ferrox.inf","Ferrox.sys","Ferrox.cat"}) {
                    using(Stream a=Open("package/"+n))
                    using(Stream b=File.OpenRead(Path.Combine(folder,"package",n)))
                        if(Digest(a)!=Digest(b)) throw new IOException("Package changed: "+n);
                }
                var psi = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"pnputil.exe"),
                    "/add-driver \"" + inf + "\"") { UseShellExecute = true, Verb = "runas" };
                using(Process p=Process.Start(psi)) {
                    if(p==null) throw new InvalidOperationException("Could not start PnPUtil.");
                    p.WaitForExit();
                    status.Text = p.ExitCode==0 ? "Staged only. Follow BRINGUP.md for approved manual binding and rollback."
                        : "Staging failed (exit " + p.ExitCode + "). No security settings changed.";
                }
            } catch(Exception e) { MessageBox.Show(form,e.Message,"Staging failed",MessageBoxButtons.OK,MessageBoxIcon.Error); }
        };
        form.Controls.AddRange(new Control[]{title,description,install,stage,open,status});
        Application.Run(form);
        return 0;
    }
}

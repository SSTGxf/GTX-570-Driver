using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Windows.Forms;
using System.Drawing;
using System.Collections.Generic;
using System.Text;

internal static class Setup {
    private static readonly string[] Names = {
        "package/Ferrox.inf", "package/Ferrox.sys", "package/Ferrox.cat",
        "Ferrox.cer", "ferrox-monitor.exe", "FerroxLabBind.exe", "BRINGUP.md", "SIGNING.md", "commit.txt", "FerroxControlCenter.exe", "hashes.txt"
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
    private static void InstallPanel(string folder) {
        string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Ferrox","Panel");
        Directory.CreateDirectory(root);
        string source = Path.Combine(folder,"FerroxControlCenter.exe");
        string version;
        using(var input = File.OpenRead(source)) version = Digest(input);
        string target = Path.Combine(root,"FerroxPanel-"+version+".exe");
        if(!File.Exists(target)) {
            string temp = target+"."+Guid.NewGuid().ToString("N");
            try {
                File.Copy(source,temp);
                using(var input = File.OpenRead(temp))
                    if(Digest(input)!=version) throw new IOException("Panel copy failed verification.");
                File.Move(temp,target);
            } finally { File.Delete(temp); }
        }
        using(var input = File.OpenRead(target))
            if(Digest(input)!=version) throw new IOException("Installed Panel failed verification.");
        string menu = Environment.GetFolderPath(Environment.SpecialFolder.Programs);
        dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell",true));
        dynamic shortcut = shell.CreateShortcut(Path.Combine(menu,"Ferrox Panel.lnk"));
        shortcut.TargetPath = target;
        shortcut.WorkingDirectory = root;
        shortcut.Save();
        using(var run = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Run",true)) {
            if(run!=null && run.GetValue("FerroxPanel")!=null)
                run.SetValue("FerroxPanel","\""+target+"\" --background");
        }
        Log(folder,"Panel installed: "+target);
    }
    private static bool ExactCertInStore(StoreName name, StoreLocation location, X509Certificate2 cert) {
        using (var store = new X509Store(name, location)) {
            try { store.Open(OpenFlags.ReadOnly | OpenFlags.OpenExistingOnly); }
            catch(CryptographicException e) {
                // A store may not exist yet. Access denied or other failures
                // must still be reported, never treated as trusted.
                uint code=unchecked((uint)e.HResult);
                if(code==0x80092004u || code==0x80070002u)return false;
                throw;
            }
            var matches=store.Certificates.Find(X509FindType.FindByThumbprint,cert.Thumbprint,false);
            bool exact=false;
            foreach(X509Certificate2 candidate in matches) {
                using(candidate) {
                    if(String.Equals(candidate.Thumbprint,cert.Thumbprint,StringComparison.OrdinalIgnoreCase) &&
                        Convert.ToBase64String(candidate.RawData)==Convert.ToBase64String(cert.RawData))exact=true;
                }
            }
            return exact;
        }
    }
    private static X509Certificate2 ReadSigningCertificate(string root) {
        string path=Path.Combine(root,"Ferrox.cer");
        using(Stream a=Open("Ferrox.cer"))
        using(Stream b=File.OpenRead(path))
            if(Digest(a)!=Digest(b))throw new InvalidDataException("Signing certificate changed.");
        var cert=new X509Certificate2(path);
        try {
            if(cert.HasPrivateKey || cert.Subject!=cert.Issuer)
                throw new InvalidDataException("Expected a public self-signed lab certificate.");
            bool codeSigning=false;
            foreach(X509Extension ext in cert.Extensions) {
                var eku=ext as X509EnhancedKeyUsageExtension;
                if(eku!=null)foreach(Oid oid in eku.EnhancedKeyUsages)
                    if(oid.Value=="1.3.6.1.5.5.7.3.3")codeSigning=true;
            }
            if(!codeSigning)throw new InvalidDataException("Certificate lacks Code Signing EKU.");
            return cert;
        } catch {cert.Dispose();throw;}
    }
    private static bool SigningPreflight(string root, out string detail) {
        var report=new StringBuilder();
        string step="verify extracted payload";
        try {
            foreach(string name in new[]{"package/Ferrox.inf","package/Ferrox.sys","package/Ferrox.cat","Ferrox.cer"})
                CheckFile(root,name);
            report.AppendLine("Package integrity: passed");
            step="read public signing certificate";
            using(var cert=ReadSigningCertificate(root)) {
                report.AppendLine("Certificate: "+cert.Thumbprint);
                report.AppendLine("Subject: "+cert.Subject);
                report.AppendLine("Validity: "+cert.NotBefore.ToUniversalTime().ToString("u")+" to "+cert.NotAfter.ToUniversalTime().ToString("u"));
                if(DateTime.Now<cert.NotBefore || DateTime.Now>cert.NotAfter) {
                    report.AppendLine("BLOCKED: signing certificate is not currently valid.");
                    detail=report.ToString();return false;
                }
                step="read Local Computer Root";
                bool rootTrusted=ExactCertInStore(StoreName.Root,StoreLocation.LocalMachine,cert);
                report.AppendLine("Local Computer Root: "+(rootTrusted?"present":"missing"));
                step="read Local Computer Trusted Publishers";
                bool publisherTrusted=ExactCertInStore(StoreName.TrustedPublisher,StoreLocation.LocalMachine,cert);
                report.AppendLine("Local Computer Trusted Publishers: "+(publisherTrusted?"present":"missing"));
                if(!rootTrusted || !publisherTrusted) {
                    step="inspect Current User stores (diagnostic only)";
                    try {
                        report.AppendLine("Current User Root: "+(ExactCertInStore(StoreName.Root,StoreLocation.CurrentUser,cert)?"present":"missing"));
                        report.AppendLine("Current User Trusted Publishers: "+(ExactCertInStore(StoreName.TrustedPublisher,StoreLocation.CurrentUser,cert)?"present":"missing"));
                    } catch(Exception e) {report.AppendLine("Current User inspection unavailable: "+e.Message);}
                    report.AppendLine("BLOCKED: 0x800B0109 / exact lab certificate trust not established in Local Computer stores.");
                    report.AppendLine("Use the CER from this exact build; see SIGNING.md. No trust settings changed.");
                    detail=report.ToString();return false;
                }
                step="validate machine certificate chain";
                using(var chain=new X509Chain(true)) {
                    chain.ChainPolicy.RevocationMode=X509RevocationMode.NoCheck;
                    chain.ChainPolicy.ApplicationPolicy.Add(new Oid("1.3.6.1.5.5.7.3.3"));
                    bool valid=chain.Build(cert);
                    report.AppendLine("Machine chain: "+(valid?"valid":"rejected"));
                    foreach(X509ChainStatus status in chain.ChainStatus)
                        report.AppendLine(status.Status+": "+status.StatusInformation.Trim());
                    if(!valid){detail=report.ToString();return false;}
                }
                report.AppendLine("Lab trust preflight passed. Windows still decides staging and kernel load eligibility.");
                detail=report.ToString();return true;
            }
        } catch(Exception e) {
            report.AppendLine("BLOCKED at "+step);
            report.AppendLine(e.GetType().FullName+" (0x"+unchecked((uint)e.HResult).ToString("X8")+")");
            report.AppendLine(e.Message);
            report.AppendLine("No trust settings changed.");
            detail=report.ToString();return false;
        }
    }
    private static void Log(string root,string message) {
        if(root==null)return;
        try { File.AppendAllText(Path.Combine(root,"setup-log.txt"),DateTime.UtcNow.ToString("o")+" "+message+Environment.NewLine); }
        catch(IOException) { } catch(UnauthorizedAccessException) { }
    }
    private static void CheckFile(string root,string name) {
        using(Stream a=Open(name))
        using(Stream b=File.OpenRead(Path.Combine(root,name.Replace('/',Path.DirectorySeparatorChar))))
            if(Digest(a)!=Digest(b))throw new IOException("Payload changed: "+name);
    }
    [STAThread]
    private static int Main(string[] args) {
        if (args.Length == 1 && args[0] == "--self-test") {
            string test = null;
            try { test = Extract(); using(var cert=ReadSigningCertificate(test)) { if(cert.RawData.Length==0)return 1; } return 0; }
            catch { return 1; }
            finally { if(test != null) Directory.Delete(test,true); }
        }
        if(args.Length==2 && (args[0]=="--expect-trusted" || args[0]=="--expect-untrusted")) {
            string test=null;
            try {
                test=Extract();string detail;
                bool actual=SigningPreflight(test,out detail);
                File.WriteAllText(args[1],detail);
                bool expected=args[0]=="--expect-trusted";
                // Negative test must be a genuine missing-store verdict,
                // not an exception or corrupted package.
                return actual==expected && (expected || detail.Contains("0x800B0109 / exact lab certificate"))?0:1;
            } catch(Exception e) {File.WriteAllText(args[1],e.ToString());return 1;}
            finally {if(test!=null)Directory.Delete(test,true);}
        }
        if (args.Length != 0) return 2;
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        var form = new Form { Text = "Ferrox Panel v0.5.8-RC.2 | Diagnostic driver 0.5.7", ClientSize = new Size(530,505),
            FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, StartPosition = FormStartPosition.CenterScreen };
        var title = new Label { Text = "FERROX", Font = new Font("Segoe UI",23,FontStyle.Bold), AutoSize = true, Location = new Point(22,16) };
        var description = new Label { Location = new Point(25,70), Size = new Size(480,115), Font = new Font("Segoe UI",10),
            Text = "Install Ferrox Panel and the diagnostic tools into your local application folder.\r\n\r\nThis is NOT a working display driver. Driver start intentionally fails. Lab-only binding requires explicit confirmation and a driver backup, then attempts verified restoration. Setup never imports certificates, changes boot security or restarts Windows." };
        var install = new Button { Text = "Install package", Location = new Point(25,195), Size = new Size(145,37) };
        var stage = new Button { Text = "Stage driver (lab only)", Location = new Point(180,195), Size = new Size(170,37), Enabled = false };
        var open = new Button { Text = "Open folder", Location = new Point(360,195), Size = new Size(140,37), Enabled = false };
        var bind = new Button { Text = "Attempt diagnostic driver install (lab only)", Location = new Point(25,242), Size = new Size(475,37), Enabled = false };
        var trust = new Button { Text = "Check certificate trust", Location = new Point(25,286), Size = new Size(475,35), Enabled = false };
        var inspect = new Button { Text = "Check GTX 570 and original driver", Location = new Point(25,328), Size = new Size(475,35), Enabled = false };
        var remove = new Button { Text = "Remove staged Ferrox package (lab only)", Location = new Point(25,370), Size = new Size(475,35), Enabled = false };
        var status = new Label { Location = new Point(25,420), Size = new Size(480,68), Text = "Step 1: Install local package. No driver changes have been made." };
        string folder = null;
        install.Click += delegate {
            try {
                folder = Extract();
                InstallPanel(folder);
                install.Enabled = false; stage.Enabled = true; open.Enabled = true; trust.Enabled = true; inspect.Enabled = true; bind.Enabled = false;
                Log(folder,"Package extracted and verified");
                status.Text = "Ferrox Panel installed in Start. Diagnostic package extracted locally.";
            } catch(Exception e) { MessageBox.Show(form,e.Message,"Setup failed",MessageBoxButtons.OK,MessageBoxIcon.Error); }
        };
        open.Click += delegate { try { Process.Start("explorer.exe", "\"" + folder + "\""); } catch(Exception e) { MessageBox.Show(form,e.Message); } };
        trust.Click += delegate {
            try {
                string detail;
                bool ready=SigningPreflight(folder,out detail);
                status.Text=ready?"Certificate preflight passed. Stage the package next.":"Certificate preflight blocked. See detailed setup-log.txt.";
                Log(folder,detail);
                MessageBox.Show(form,detail,"Driver signing preflight",MessageBoxButtons.OK,ready?MessageBoxIcon.Information:MessageBoxIcon.Warning);
            } catch(Exception e) {MessageBox.Show(form,e.Message,"Signing check failed",MessageBoxButtons.OK,MessageBoxIcon.Error);}
        };
        stage.Click += delegate {
            bind.Enabled=false;
            if(MessageBox.Show(form,"Only proceed in a separately approved isolated Windows lab with a debugger, backup, recovery media and existing test trust. The package is diagnostic and will fail to start if bound. Staging adds it to the driver store but does not bind it. Continue?", "Confirm lab staging",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes) return;
            try {
                string detail;
                if(!SigningPreflight(folder,out detail)) {
                    status.Text="Staging blocked: signing preflight failed. See setup-log.txt.";
                    Log(folder,detail);
                    MessageBox.Show(form,detail,"Driver signing preflight",MessageBoxButtons.OK,MessageBoxIcon.Warning);return;
                }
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
                    bind.Enabled = p.ExitCode==0;
                    remove.Enabled = p.ExitCode==0;
                    Log(folder,"Driver staging exit "+p.ExitCode);
                    status.Text = p.ExitCode==0 ? "Staged only. Follow BRINGUP.md for approved manual binding and rollback."
                        : "Staging failed (exit " + p.ExitCode + "). No security settings changed.";
                }
            } catch(Exception e) { MessageBox.Show(form,e.Message,"Staging failed",MessageBoxButtons.OK,MessageBoxIcon.Error); }
        };
        bind.Click += delegate {
            if(MessageBox.Show(form,"This attempts to bind the intentionally failing diagnostic driver to a single secondary GTX 570. Only use an independently reviewed isolated Windows lab with debugger, recovery media, image backup and existing test trust. Continue to the hardware check and second confirmation?", "Diagnostic binding",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes) return;
            try {
                string detail;
                if(!SigningPreflight(folder,out detail)) {Log(folder,detail);bind.Enabled=false;MessageBox.Show(form,detail,"Driver signing preflight",MessageBoxButtons.OK,MessageBoxIcon.Warning);return;}
                foreach(string n in new[]{"package/Ferrox.inf","package/Ferrox.sys","package/Ferrox.cat","FerroxLabBind.exe"}) {
                    using(Stream a=Open(n))
                    using(Stream b=File.OpenRead(Path.Combine(folder,n.Replace('/',Path.DirectorySeparatorChar))))
                        if(Digest(a)!=Digest(b))throw new IOException("Package changed: "+n);
                }
                var psi = new ProcessStartInfo(Path.Combine(folder,"FerroxLabBind.exe"),
                    "\""+Path.Combine(folder,"package","Ferrox.inf")+"\"") {UseShellExecute=true,Verb="runas"};
                using(Process p=Process.Start(psi)) {
                    if(p==null)throw new InvalidOperationException("Could not launch lab helper.");
                    p.WaitForExit();
                    status.Text=p.ExitCode==0 ? "Diagnostic attempt accepted; original NVIDIA driver verified. See binding record." :
                        p.ExitCode==4 ? "Binding cancelled before driver backup or replacement." :
                        p.ExitCode==8 ? "RESTORATION UNVERIFIED. Follow BRINGUP.md. Do not retry." :
                        "Diagnostic helper exit "+p.ExitCode+". Inspect console and binding record.";
                    bind.Enabled=false;
                    if(p.ExitCode!=0 && p.ExitCode!=4)remove.Enabled=false;
                    Log(folder,"Diagnostic binding helper exit "+p.ExitCode);
                }
            } catch(Exception e) {bind.Enabled=false;remove.Enabled=false;Log(folder,e.Message);MessageBox.Show(form,e.Message,"Binding failed",MessageBoxButtons.OK,MessageBoxIcon.Error);}
        };
        inspect.Click += delegate {
            try {
                CheckFile(folder,"FerroxLabBind.exe");
                var psi=new ProcessStartInfo(Path.Combine(folder,"FerroxLabBind.exe"),"--inspect") {
                    UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true
                };
                using(Process p=Process.Start(psi)) {
                    if(p==null)throw new IOException("Cannot start device inspection.");
                    string result=p.StandardOutput.ReadToEnd();p.WaitForExit();
                    Log(folder,"Target check exit "+p.ExitCode+" "+result);
                    status.Text=p.ExitCode==0?"Target check passed. Original NVIDIA driver started.":"Target check blocked. See details.";
                    MessageBox.Show(form,result,"GTX 570 inspection");
                }
            } catch(Exception e) {Log(folder,e.Message);MessageBox.Show(form,e.Message,"Device inspection failed");}
        };
        remove.Click += delegate {
            if(MessageBox.Show(form,"Remove only the exact staged Ferrox package? The original NVIDIA driver must be healthy. Backup and logs are kept. No forced removal or reboot.","Remove diagnostic package",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            try {
                foreach(string n in new[]{"package/Ferrox.inf","package/Ferrox.sys","package/Ferrox.cat","FerroxLabBind.exe"})CheckFile(folder,n);
                var psi=new ProcessStartInfo(Path.Combine(folder,"FerroxLabBind.exe"),"--unstage \""+Path.Combine(folder,"package","Ferrox.inf")+"\"") {UseShellExecute=true,Verb="runas"};
                using(Process p=Process.Start(psi)) {
                    if(p==null)throw new IOException("Cannot start package removal.");
                    p.WaitForExit();Log(folder,"Package removal exit "+p.ExitCode);
                    status.Text=p.ExitCode==0?"Ferrox package removed. Backup and logs retained.":"Removal refused or unverified. See BRINGUP.md.";
                    if(p.ExitCode==0){remove.Enabled=false;bind.Enabled=false;}
                }
            } catch(Exception e) {Log(folder,e.Message);MessageBox.Show(form,e.Message,"Package removal failed");}
        };
        form.Controls.AddRange(new Control[]{title,description,install,stage,open,bind,trust,inspect,remove,status});
        Application.Run(form);
        return 0;
    }
}

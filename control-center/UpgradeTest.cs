using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Web.Script.Serialization;
using Ferrox.ControlCenter;

// Compiled alongside the first RC's client. No network, persistent keys or device changes.
internal static class UpgradeTest {
    static void Require(bool value) {
        if(!value) throw new InvalidDataException("RC upgrade regression");
    }
    static void Test(string setup) {
        const string tag="v0.5.9-dev";
        var releases=new[]{new Release {
            tag_name=tag, prerelease=true,
            assets=new[]{new Asset{name="FerroxSetup.exe"},new Asset{name="ferrox.json"},new Asset{name="ferrox.sig"}}
        }};
        Require(Updates.Select(releases,"Stable")==null);
        Require(Updates.Select(releases,"Developer").tag_name==tag);
        var gpu=new Adapter{Id=@"PCI\VEN_10DE&DEV_1081&SUBSYS_15723842&REV_A1"};
        var package=new Manifest{Tag=tag,Channel="Developer",Device="1081",MinBuild=19041,
            Driver="0.5.9.0",Size=new FileInfo(setup).Length};
        using(var hash=SHA256.Create())
        using(var file=File.OpenRead(setup))
            package.Sha256=BitConverter.ToString(hash.ComputeHash(file)).Replace("-","");
        var bytes=new JavaScriptSerializer().Serialize(package);
        var payload=System.Text.Encoding.UTF8.GetBytes(bytes);
        using(var key=new RSACng(2048)) {
            var request=new CertificateRequest("CN=Temporary RC test",key,HashAlgorithmName.SHA256,RSASignaturePadding.Pkcs1);
            using(var cert=request.CreateSelfSigned(DateTimeOffset.UtcNow.AddMinutes(-1),DateTimeOffset.UtcNow.AddMinutes(5))) {
                var signature=key.SignData(payload,HashAlgorithmName.SHA256,RSASignaturePadding.Pkcs1);
                var manifest=Updates.Verify(payload,signature,cert);
                Updates.Validate(manifest,tag,"Developer",gpu,26300);
                File.Copy(setup,Storage.FilePath(manifest.Sha256+".exe"));
                string path=Updates.Download(manifest);
                using(var process=Process.Start(new ProcessStartInfo(path,"--self-test"){UseShellExecute=false})) {
                    Require(process.WaitForExit(60000) && process.ExitCode==0);
                }
                payload[0]^=1;
                try {
                    Updates.Verify(payload,signature,cert);
                    throw new InvalidDataException("Altered manifest accepted");
                } catch(CryptographicException) {}
            }
        }
    }
    public static void Main(string[] args) {
        Storage.Root=Path.Combine(Path.GetTempPath(),"FerroxUpgrade-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(Storage.Root);
        try {Test(args[0]);}
        finally {Directory.Delete(Storage.Root,true);}
        Console.WriteLine("RC to development package: channel, signed manifest, cached package, setup extraction and tamper rejection passed.");
    }
}

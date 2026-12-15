# Ferrox lab signing and error 0x800B0109

This diagnostic is not a production driver. Its StartDevice deliberately fails. Do not alter signing policy or certificate trust on a daily-use Windows installation.

## Why staging fails

0x800B0109 is CERT_E_UNTRUSTEDROOT: the catalog's signing chain ends at a root Windows does not trust. The package is rejected before GPU access. Importing a lab certificate is distinct from kernel-mode code integrity policy; even correct Authenticode trust cannot guarantee driver loading.

## Existing package: authorized isolated lab only

1. Prepare a disposable Windows installation with separate primary display, debugger, recovery image and already approved test-signing policy as in BRINGUP.md. Rehearse restoration before binding.
2. Obtain the exact successful GitHub Actions run and inspect the source/commit. Compare the public certificate SHA256 with the value printed by the signing job, independently of the downloaded executable. Verify the SYS, INF, CAT and certificate against hashes.txt. Do not trust a certificate solely because an executable carries it.
3. From the extracted package root, inspect the public certificate with PowerShell:

    Get-FileHash .\Ferrox.cer -Algorithm SHA256
    $cert = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new((Resolve-Path .\Ferrox.cer).Path)
    $cert | Format-List Subject,Issuer,Thumbprint,NotBefore,NotAfter

4. Only after the independently reviewed certificate is approved for this isolated lab, the lab administrator can import the exact public CER to Local Computer Trusted Root Certification Authorities and Trusted Publishers using certlm.msc or Microsoft's documented test-certificate procedure. Never import a PFX/private key into the test machine. The installer will not modify certificate stores or boot settings.
5. Verify the embedded SYS signature and INF/SYS catalog membership using SignTool /pa as described in BRINGUP.md. Run Check certificate trust, then Stage driver. A successful stage is not a successful hardware start. If Windows kernel policy blocks loading, stop and use a correctly provisioned lab or a Microsoft-signed driver.
6. Restore the lab image after testing. If manually removing trust, remove only the exact newly imported thumbprint from the two Local Computer stores, not other certificates.

Microsoft references:
- https://learn.microsoft.com/windows-hardware/drivers/install/installing-a-test-certificate-on-a-test-computer
- https://learn.microsoft.com/windows-hardware/drivers/install/verifying-the-signature-of-a-test-signed-driver-file
- https://learn.microsoft.com/windows-hardware/drivers/install/the-testsigning-boot-configuration-option

## Optional persistent test identity for CI

Normal push and pull request builds keep using a per-run certificate. Only a manually dispatched WDK workflow on main can use a maintainer-configured persistent self-signed code-signing certificate. Use an isolated signing machine to generate a dedicated test certificate with exportable key, Code Signing EKU and an appropriate validity period. Protect the PFX with a strong password. Add the Base64 PFX and password as repository Actions secrets FERROX_TEST_PFX_B64 and FERROX_TEST_PFX_PASSWORD, respectively. Never commit a PFX, password or private key. Restrict who can modify workflows or dispatch privileged builds; review main before dispatch. The signing job imports into CurrentUser\My, deletes the temporary PFX and removes the key after signing. It publishes only the public CER and fingerprint. A persistent lab certificate is NOT Microsoft production signing. Revoke/remove lab trust if its key is compromised. If no secrets are configured, the workflow uses an ephemeral identity.

For normal distribution, obtain Microsoft driver signing via the Hardware Developer Program and qualify the operational driver. No test-certificate workflow grants normal production kernel trust.

For v0.5.4 manual dispatch, select `persistent_lab_signing` to require the configured lab identity. The build fails if the required secrets are missing. Normal push builds still use an ephemeral certificate. This option does not provision a certificate or establish trust on a test computer.

## v0.5.5
The GUI records preflight details in setup-log.txt, including the exact failing step and HRESULT if an exception occurs. Current User trust is reported for diagnosis, but never substitutes for Local Computer trust. The signing-diagnostics CI artifact contains the untrusted/trusted self-test reports and Windows staging output when available. A green job requires real staging on the disposable Windows runner; no device is bound.

To provision a persistent lab identity once, a repository maintainer may run the reviewed script `scripts/New-LabSigningIdentity.ps1 -PublicCertificatePath <new-file.cer>` on a dedicated signing workstation with GitHub CLI authenticated. The script refuses to overwrite existing secrets. Keep the public CER for independent fingerprint verification; do not share private keys. Dispatch the WDK workflow manually on main with `persistent_lab_signing` enabled. Only those builds use the provisioned identity; push builds still use ephemeral signing. The installer never establishes trust automatically.

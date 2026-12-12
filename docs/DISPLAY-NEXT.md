# Display development branch (not a release)
Based on v0.4.3. Integrate v0.4.4 monitor transport separately before enabling any active path.
## 0.4.5
Fixed-mode path policy requires independently verified connector-to-scanout association, validated POST mapping and monitor timing. Supports one source and one target, identity transforms only. IsSupportedVidPn handles a null desired VidPN; nonempty VidPN negotiation, mode-set acquisition/release, commit, visibility and hardware capability DDIs remain blocked. A firmware target ID alone is not evidence of a DCB connector route.
Reference: https://learn.microsoft.com/en-us/windows-hardware/drivers/display/vidpn-objects-and-interfaces

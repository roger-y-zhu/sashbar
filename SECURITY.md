# Security

## Reporting a problem

Please report security problems privately through [GitHub's vulnerability reporting](https://github.com/roger-y-zhu/sashbar/security/advisories/new), which is also under the **Security** tab. Do not open a public issue for them.

Say which Sashbar version and Windows build you use, what happens and how to reproduce it. Check logs and screenshots for private information, such as window titles, before attaching them.

Only the latest release receives fixes.

## Checking a download

Releases after 0.1.0 are built by GitHub Actions from this repository. With the [GitHub CLI](https://cli.github.com) signed in, you can check that a file came from that build:

```powershell
gh attestation verify sashbar-0.2.0-setup.exe --repo roger-y-zhu/sashbar
```

You can also compare the output of `Get-FileHash sashbar-0.2.0-setup.exe` with `SHA256SUMS.txt` on the release page. Use the version number of the file you downloaded.

The installer is not code signed, so Windows can still warn about it. These checks show where a file was built. They do not show that it is free of faults.

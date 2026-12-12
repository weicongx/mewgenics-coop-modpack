# Builds the installer with the C# compiler that ships with Windows.
$here = $PSScriptRoot; $payload = (Resolve-Path "$here\..\payload").Path
$res = Get-ChildItem $payload -Recurse -File | ForEach-Object { '/resource:"{0}","payload/{1}"' -f $_.FullName, $_.FullName.Substring($payload.Length + 1).Replace('\', '/') }
$rsp = "$env:TEMP\mgpack-build.rsp"; Set-Content $rsp $res -Encoding UTF8
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /optimize+ /debug- "/out:$here\..\Mewgenics-Coop-Modpack-Installer.exe" "/win32manifest:$here\app.manifest" "/resource:$here\files.txt,files.txt" "@$rsp" "$here\Installer.cs"

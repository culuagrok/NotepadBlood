# Notepad Blood

A Windows x64 port of NotepadGo 1.7.0. Blood manages documents, sessions, file conversion, merge, Markdown and editor commands. A C bridge hosts native Win32 windows and RichEdit controls.

Download the portable ZIP from [Releases](https://github.com/culuagrok/NotepadBlood/releases), extract it to a writable folder and run `NotepadBlood.exe`. The executable is not code-signed, so Windows SmartScreen may warn you the first time. Compare the file with `SHA256SUMS` if you want to verify it. You can also [build from source](docs/build.md).

Diagrams and formulas need the Microsoft Edge WebView2 Runtime, which Windows 11 includes. To bring over notes, choose **File → Import NotepadGo session** and select the old `Session\session.json`.

[Editor guide](docs/guide.md) · [Migration tasks](docs/tasks.md) · [Benchmarks](docs/benchmark.md) · [Work log](logs/2026-12-26.md)

![Offline formulas and a Mermaid flowchart beside the Markdown source](docs/preview.png)

Released under the [MIT License](LICENSE). Bundled components keep their own licenses: [WebView2 SDK](native/vendor/WebView2-LICENSE.txt), [MathJax](assets/render/mathjax/LICENSE) and [Pele](assets/render/pele/LICENSE).


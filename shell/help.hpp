#pragma once

// Large, topic based help system for Pixel::Shell.
// Kept in its own header so the interpreter, the script entry point and the
// UI can all use the same manual without embedding help strings in code.

#include "../src/IO/text.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace Pixel::Shell::Help {

inline std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> result = Pixel::IO::splitLines(text);

    while (!result.empty() && result.front().empty())
        result.erase(result.begin());

    while (!result.empty() && result.back().empty())
        result.pop_back();

    return result;
}

inline std::string normalize(const std::string& name) {
    return Pixel::IO::lower(Pixel::IO::trim(name));
}

inline std::vector<std::string> greeting() {
    return {
        " --- Pixel - Shell --- ",
        "",
        "Type 'help' for the index, 'help all' for the full manual.",
        "Type 'help <topic>' for a specific topic, e.g. 'help bash'.",
        "",
    };
}

inline std::vector<std::string> topicList() {
    return lines(R"help(
Pixel Shell manual
==================

  help start           quick start and the first commands
  help syntax          variables, expressions, if/else, pipelines
  help bash            Bash/POSIX commands, redirection and quoting
  help powershell      PowerShell cmdlet aliases and parameter mapping
  help files           files, directories, paths and permissions
  help text            text search, filtering, sorting and counting
  help processes       process inspection and signals
  help system          machine, users, time, disks and environment
  help network         network inspection and downloads
  help git             version control commands
  help scripts         scripts, loops, shell scripts and automation
  help io              Pixel::IO text input/output layer
  help ui              Pixel::UI::Window and the 800x500 shell window
  help security        trusted input, /bin/sh -c and side effects
  help examples        copy/paste examples
  help commands        complete alias and builtin reference
  help troubleshooting common errors and fixes
  help all             print every topic

Search: help search <word>       Example: help search process
Command: help <command>          Example: help Get-ChildItem
)help");
}

inline std::vector<std::string> overview() {
    return topicList();
}

inline std::vector<std::string> startTopic() {
    return lines(R"help(
START - quick start
===================

1. Start a shell with a desktop window:

     Pixel::UI::Window window(800, 500);
     Pixel::Shell::sh(window);

2. Start it headless on the framebuffer/TTY:

     Pixel::Screen screen;
     Pixel::shell::_sh(screen);

3. Run commands without any renderer:

     Pixel::Shell::Session session;
     session.submit("pwd");
     session.submit("echo ready");
     session.submit("exit");

4. Ask for help inside the shell:

     help                 overview
     help start           this topic
     help bash            real system commands
     help powershell      cmdlet aliases
     help commands        every builtin and alias
     help all             the complete manual

First commands
--------------

     pwd                  print the shell working directory
     ls -la               list all files, including hidden ones
     cd /tmp              change the shell working directory
     echo "hello world"   print text
     cat file.txt         print a file
     grep -i pixel file.txt   search a file, ignoring case
     ps -ef               list real processes
     help security        read this before running untrusted text

Navigation
----------

     mouse wheel / PageUp     scroll toward older lines
     mouse wheel / PageDown   scroll toward newer lines
     Home / End               oldest / newest scrollback
     Up / Down                command history
     Ctrl-C                   exit the shell
     settings button / Ctrl-S open the settings overlay

PIXEL SHELL stays at the top left, the settings button at the top right, and the
pwd in the prompt at the bottom left. The settings overlay is drawn in the same
buffer; it offers themes, font sizes and cursor blink speeds.

The shell is a command launcher, not a sandbox. Commands can read, write and
delete real files. Use a scratch directory while learning.
)help");
}

inline std::vector<std::string> syntaxTopic() {
    return lines(R"help(
SYNTAX - variables, expressions and control flow
================================================

Assignments
-----------

     $speed = 60
     $name = "Pixel"
     set total=42

Variable names are case sensitive. A leading '$' is stripped for storage.
Assignments are shell state; they are also exported to child commands as
environment variables, so both of these work:

     echo $speed
     sh -c 'echo $speed'

Expressions
-----------

C-style operators are evaluated by Pixel::Shell::Value:

     $a = 2 + 3 * 4
     $b = ($a - 2) / 3
     if ($a >= 20 && $b != 0) { echo "ok" }
     if ($a == 20 || $b < 0) { echo "fallback" } else { echo "other" }

Supported operators:

     +  -  *  /       arithmetic
     == != < <= > >=  comparison
     && || !          boolean logic
     ( )              grouping

Number strings are compared numerically; other strings are compared
lexicographically. Division by zero reports an error line instead of ending
the session.

if / else
---------

     if ($speed >= 60 && $speed < 120) {
         echo "fast"
     } else {
         echo "slow"
     }

A block may be written on one line or across several lines. While a block is
open, the prompt changes to "... ". Submit "}" to execute it.

Pipelines
---------

     ls -la | grep src
     Get-Process | grep -i pixel
     cat access.log | grep ERROR | sort | uniq -c

Each stage is a real /bin/sh -c process. The output of one stage becomes the
stdin of the next stage, including stderr.

Shell operators
---------------

Pixel parses command chains itself:

     cls && help          run help only when cls succeeded
     false || help        run help only when false failed
     echo a && echo b || echo c   && binds tighter than ||

Chains short-circuit and work with builtins as well as real commands. A chain
may even contain assignments or if/else blocks. Redirection, command
substitution and other POSIX operators stay in the command source and are
handled by /bin/sh -c:

     echo ready > status.txt
     cat missing.txt 2>&1
     echo $(date +%Y)

History and editing
-------------------

     Up / Down      command history
     Backspace      delete one UTF-8 code point
     Esc            clear the current input line
     Ctrl-C         end the session
     Ctrl-D         end the session when the input line is empty
)help");
}

inline std::vector<std::string> bashTopic() {
    return lines(R"help(
BASH - real POSIX commands
==========================

Every non-builtin command is executed as:

     /bin/sh -c '<original command source>'

with the shell working directory and environment variables from the session.
This means real binaries, real files, real globs and real shell operators are
available. There is no virtual filesystem.

Useful groups
-------------

     pwd, cd, ls, mkdir, rmdir, touch, cp, mv, rm, ln
     cat, head, tail, grep, sed, awk, cut, sort, uniq, wc, tr
     find, xargs, file, du, df, stat
     ps, top, kill, pkill, jobs, sleep
     date, cal, uptime, whoami, id, uname, hostname
     env, printenv, export, which, command
     curl, wget, ssh, scp, ping, ip, dig
     git, make, cmake, ninja, gcc, g++, python3

Redirection
-----------

     echo first > out.txt       overwrite a file
     echo more >> out.txt       append to a file
     cat out.txt | grep first   pipe stdout
     cat missing 2>&1           stderr to stdout
     grep x < in.txt            stdin from a file
     echo a && echo b           Pixel chain: run b on success
     echo a || echo b           Pixel chain: run b on failure

Quoting
-------

     echo "hello world"         one argument containing a space
     echo 'literal $HOME'       no expansion
     echo "$HOME"               expand an environment variable
     echo speed is $speed       expand a Pixel variable
     echo file\#1               literal '#'
     echo "quote: 'x'"          single quotes inside double quotes

Globs are handled by /bin/sh, not by the Pixel lexer:

     ls *.hpp
     find . -name '*.cpp'
     cp shell/*.hpp backup/

Exit status
-----------

A command that exits non-zero adds an error line with the real exit code.
Output is captured; stderr is merged into stdout so nothing is hidden.
)help");
}

inline std::vector<std::string> powershellTopic() {
    return lines(R"help(
POWERSHELL - cmdlet aliases
===========================

PowerShell spellings are translated to POSIX equivalents. The original Pixel
syntax still uses C-style if/else and operators.

Common aliases
--------------

     Write-Output / Write-Host      echo
     Get-ChildItem / dir            ls -la
     Get-Content / type             cat
     Set-Location / cd              builtin directory change
     Get-Location / pwd             builtin directory print
     New-Item                       mkdir -p or touch
     Remove-Item                    rm -r
     Copy-Item                      cp -r
     Move-Item / Rename-Item        mv
     Get-Process                    ps -eo pid,comm,pcpu
     Stop-Process                   kill or pkill
     Select-String                  grep (case-insensitive by default)
     Sort-Object                    sort
     Measure-Object                 wc
     Get-Date                       date
     Get-Command                    command -v
     Test-Path                      test -e plus True/False output
     Clear-Host / cls               clear shell scrollback
     Get-Help / help / man          this help system
     Exit / quit                    end the session

Parameter mapping
-----------------

     Get-ChildItem -Path src -Recurse     ls -la -R src
     Get-Content log.txt -Tail 20         tail -n 20 log.txt
     Get-Content log.txt -Head 20         head -n 20 log.txt
     Get-Process -Name pixel              ps -eo pid,comm,pcpu | grep -i pixel
     Select-String -Pattern error file    grep -i -- error file
     Select-String -Pattern error -CaseSensitive file   grep -- error file
     New-Item -ItemType Directory -Path build   mkdir -p build
     New-Item -Path notes.txt             touch notes.txt
     Remove-Item build -Force             rm -rf build
     Stop-Process -Id 1234                kill 1234
     Stop-Process -Name pixel             pkill -- pixel
     Select-Object -First 10              head -n 10
     Select-Object -Last 10               tail -n 10
     Format-Table                         column -t

Case sensitivity
----------------

Select-String is case-insensitive by default, matching PowerShell. Add
-CaseSensitive to get normal grep behaviour.

Limitations
-----------

PowerShell scriptblocks, object pipelines and .NET types are not interpreted.
Where-Object is mapped to grep, so text filters work but property expressions
do not. Use the real POSIX command when an alias is not enough.
)help");
}

inline std::vector<std::string> filesTopic() {
    return lines(R"help(
FILES - directories and paths
=============================

     pwd                         print working directory
     cd /tmp                     change directory
     cd                          go to $HOME
     cd -                        go to the previous directory
     ls                          list directory
     ls -la                      list all entries with details
     ls -lh                      human readable sizes
     mkdir -p a/b/c              create nested directories
     rmdir empty-dir             remove an empty directory
     touch file.txt              create an empty file / update timestamp
     cp -r src backup            copy recursively
     mv old.txt new.txt          move or rename
     rm file.txt                 remove a file
     rm -r dir                   remove a directory tree
     ln -s target link           create a symbolic link
     file binary                 detect file type
     du -sh dir                  directory size
     df -h                       filesystem usage

PowerShell equivalents
----------------------

     Get-ChildItem               ls -la
     New-Item -ItemType Directory -Path build    mkdir -p build
     New-Item -Path file.txt     touch file.txt
     Copy-Item -Recurse          cp -r
     Move-Item                   mv
     Remove-Item -Force          rm -rf
     Test-Path path              test -e path

The builtin cd changes only the shell session's working directory. The host
process that embedded Pixel::Shell keeps its own directory. Every spawned
command is started with chdir() to the shell working directory.

Always quote paths containing spaces:

     cp "My Project/file.txt" "My Project/backup.txt"
)help");
}

inline std::vector<std::string> textTopic() {
    return lines(R"help(
TEXT - search, filter and transform
===================================

     cat file.txt               print whole file
     head -n 20 file.txt        first 20 lines
     tail -n 20 file.txt        last 20 lines
     tail -f log.txt            follow a growing log
     grep -i error log.txt      case-insensitive search
     grep -R -n "TODO" .        recursive search with line numbers
     grep -v '^#' config        invert the match
     sed 's/old/new/g' file     replace text
     awk '{print $1}' file      print the first field
     cut -d: -f1 /etc/passwd    cut by delimiter
     sort file.txt              sort lines
     sort -u file.txt           sort and remove duplicates
     uniq -c file.txt           count adjacent duplicates
     wc -l file.txt             count lines
     tr '[:lower:]' '[:upper:]' < file.txt

Pipelines are the normal way to combine these:

     cat access.log | grep ERROR | sort | uniq -c
     Get-Content app.log | Select-String -Pattern warn | Measure-Object -Line
     find . -name '*.cpp' | xargs grep -n "TODO"

PowerShell text aliases
-----------------------

     Select-String              grep -i
     Sort-Object                sort
     Measure-Object             wc
     Select-Object -First N     head -n N
     Select-Object -Last N      tail -n N
     Where-Object               grep (text only)
     Format-Table               column -t
     Out-String                 cat

Remember that stderr is merged into stdout, so error messages also appear in
the scrollback and can be filtered.
)help");
}

inline std::vector<std::string> processesTopic() {
    return lines(R"help(
PROCESSES - inspect and signal
==============================

     ps -ef                     every process, full format
     ps -eo pid,comm,pcpu       id, name and CPU usage
     Get-Process                same as ps -eo pid,comm,pcpu
     Get-Process -Name pixel    filter by name, case-insensitive
     top                        interactive process viewer
     kill 1234                  send SIGTERM to a process
     kill -9 1234               send SIGKILL
     pkill -f pixel             kill processes matching a command line
     Stop-Process -Id 1234      kill 1234
     Stop-Process -Name pixel   pkill -- pixel
     jobs                       shell jobs (where supported)
     sleep 2                    wait two seconds

Examples
--------

     ps -ef | grep -v grep | head -n 20
     Get-Process | Select-String -Pattern shell
     pkill -f 'pixel_shell_test'

Signals are real. Do not kill processes you did not start. Stop-Process and
pkill match names, not Pixel-internal objects.
)help");
}

inline std::vector<std::string> systemTopic() {
    return lines(R"help(
SYSTEM - machine, users, time and environment
=============================================

     uname -a                   kernel and architecture
     hostname                   machine name
     whoami / id                current user and groups
     date / date -u             local and UTC time
     Get-Date                   date
     uptime                     load and running time
     env / printenv             environment variables
     echo $HOME                 home directory
     echo $PATH                 executable search path
     set name=Pixel             set a Pixel variable
     echo $name                 expand a Pixel variable
     which cmake               locate an executable
     command -v python3        check availability
     lscpu / free -h            CPU and memory information
     df -h / du -sh .           disk space
     systemctl status name      service status (Linux with systemd)

Pixel variables are exported to child commands. A value set with '$x = 1' is
visible as the environment variable 'x' in /bin/sh -c commands.
Environment variables are visible to 'echo' as well:

     echo $PATH
     echo ${HOME}/bin

The shell does not change the global environment of the embedding program.
)help");
}

inline std::vector<std::string> networkTopic() {
    return lines(R"help(
NETWORK - inspection and transfer
=================================

     ip addr                    interfaces and addresses
     ip route                   routing table
     ping -c 4 host             ICMP reachability
     dig example.com            DNS lookup
     curl -I https://example.com   HTTP headers
     curl -O URL                download a file
     wget URL                   download a file
     ssh user@host              remote shell
     scp file user@host:/path   copy over SSH
     ss -ltnp                   listening sockets
     netstat -tulpn             sockets (if installed)

Network commands are real processes and may need packages that are not
installed on every system. They honour the normal environment, including
proxy variables such as HTTP_PROXY and HTTPS_PROXY.
)help");
}

inline std::vector<std::string> gitTopic() {
    return lines(R"help(
GIT - version control
=====================

     git status                 working tree state
     git log --oneline -n 10    recent commits
     git diff                   unstaged changes
     git add .                  stage changes
     git commit -m "message"    commit staged changes
     git branch -a              list branches
     git switch -c feature      create and switch branch
     git fetch                  fetch remotes
     git pull                   fetch and merge
     git push                   push commits
     git stash                  temporarily store changes
     git show HEAD              inspect a commit

The Pixel project itself is not a git checkout in every distribution, so
'git status' may report that there is no repository. Commands run in the
shell working directory; use 'cd path' first when needed.
)help");
}

inline std::vector<std::string> scriptsTopic() {
    return lines(R"help(
SCRIPTS - automation
====================

Headless session mode
---------------------

     Pixel::Shell::Session session;
     session.submit("pwd");
     session.submit("echo ready");
     session.submit("exit");

Each submit() call takes one physical line and keeps the same session state.
Variables and multi-line blocks work exactly as in the interactive shell:

     session.submit("$x = 3");
     session.submit("if ($x > 2) { echo big }");

POSIX shell scripts
-------------------

     sh script.sh
     bash script.sh
     chmod +x script.sh && ./script.sh

Because commands are real, all normal shell constructs are available inside
a script file. You can generate scripts with redirection:

     echo 'echo generated' > tmp.sh
     sh tmp.sh

Automation examples
-------------------

     mkdir -p build && cd build && cmake .. && cmake --build .
     find . -name '*.cpp' | xargs wc -l
     for f in *.txt; do echo "== $f"; cat "$f"; done

The 'for' loop above is handled by /bin/sh -c, not by the Pixel parser. Pixel
itself supports assignments, expressions, if/else and pipelines. Use real
shell scripts for loops, functions and case statements.
)help");
}

inline std::vector<std::string> ioTopic() {
    return lines(R"help(
IO - Pixel::IO text input/output
================================

The shell's text layer lives in Pixel::IO, declared in src/IO/text.hpp.

Lines and strings
-----------------

     Pixel::IO::lower(value)              lowercase copy
     Pixel::IO::upper(value)              uppercase copy
     Pixel::IO::trim(value)               remove outer whitespace
     Pixel::IO::containsIgnoreCase(a,b)   case-insensitive search
     Pixel::IO::splitLines(text)          string -> vector<string>
     Pixel::IO::joinLines(lines)          vector<string> -> string
     Pixel::IO::quoteArgument(value)      POSIX single-quote escaping
     Pixel::IO::hasShellMetacharacters(s) detect > < & ; globs and $( )
     Pixel::IO::appendLine(deque,line,max) bounded scrollback append
     Pixel::IO::visibleLines(deque,n)     last n scrollback lines
     Pixel::IO::scrollLimit(total,vis)    maximum scroll offset
     Pixel::IO::clampScrollOffset(...)    keep an offset in range
     Pixel::IO::scrollBack(offset,n)      move toward older lines
     Pixel::IO::scrollForward(offset,n)   move toward newer lines
     Pixel::IO::scrollToBottom(offset)    newest line visible again
     Pixel::IO::scrollToTop(offset,...)   oldest visible scrollback
     Pixel::IO::visibleLines(deque,n,off) scrolled slice of scrollback
     Pixel::IO::printLines(sink,lines)    print a batch into any sink

Classes
-------

     Pixel::IO::RawTerminal    RAII raw stdin, restores the terminal
     Pixel::IO::readByte()     one byte from stdin, -1 on EOF
     Pixel::IO::readLine()     one canonical line from std::cin
     Pixel::IO::KeyCode        logical keys (Up, Down, Enter, Text, ...)
     Pixel::IO::InputEvent     key/text/eof/raw event from a byte stream
     Pixel::IO::InputDecoder   byte stream -> InputEvent, injectable for tests
     Pixel::IO::readInput()    decode from stdin or an injected reader
     Pixel::IO::TextInput      editable line plus history
     Pixel::IO::TextOutput     bounded deque with scroll offset
     Pixel::IO::IgnoreSigPipe  temporary SIGPIPE suppression during writes
     Pixel::IO::renderTTY(screen, view, background)

Input decoding
--------------

ESC [ A / ESC O A               KeyCode::Up
ESC [ B / ESC O B               KeyCode::Down
ESC [ 5 ~ / ESC [ 6 ~           PageUp / PageDown
ESC [ H / ESC [ F               Home / End
CR or LF                        Enter
BS or DEL                       Backspace
0x03 / 0x04 / 0x13              Ctrl-C / Ctrl-D / Ctrl-S
printable ASCII or UTF-8        Text
EOF                             eof = true

InputDecoder polls briefly after ESC so split escape sequences still work.
readInput(reader, ready) lets tests feed bytes without opening a terminal.

ShellView
---------

Pixel::IO stays pure I/O: it has no ShellView, palette or drawing helpers.
Pixel::Shell::ShellView renders a Pixel::Shell::Session. Its onInput(event)
method is the single bridge used by both the TTY decoder and SDL: SDL keys are
converted to InputEvent values in onEvent(). Up/Down call historyBack() and
historyForward(), which write the recalled command directly into Session::input;
Enter then submits that exact line. Pixel::UI::ShellView is a UI-facing alias of
that single class. Pixel::Animation aliases Pixel::UI::Animation.

Framebuffers are still exposed as _Screen::Screen_ and Pixel::Screen; the text
I/O helpers above are the recommended way to feed or drain them.
)help");
}

inline std::vector<std::string> uiTopic() {
    return lines(R"help(
UI - Pixel::UI::Window
======================

The shell desktop window is 800 pixels wide and 500 pixels high.

     Pixel::UI::Window window(800, 500);
     Pixel::Shell::sh(window);

Entry points
------------

     Pixel::Shell::sh(window)       owns the SDL update/render loop
     Pixel::Shell::_sh(screen)      framebuffer/TTY entry point
     Pixel::shell::_sh(screen)      lowercase alias, same function
     Pixel::Shell::sh()             auto: desktop when DISPLAY exists
     Pixel::Shell::shellScreen()    singleton framebuffer screen

Embedded usage
--------------

     Pixel::UI::Window window(800, 500);
     if (!window.create())
         return EXIT_FAILURE;

     Pixel::Shell::Session session;
     Pixel::Shell::ShellView view(session);
     window.addObject(&view);
     view.startInput();

     while (window.running && !session.done) {
         window.update();
         window.render();
         SDL_Delay(16);
     }

     view.stopInput();
     window.removeObject(&view);

ShellView must outlive its registration in window.objects. startInput() and
stopInput() are no-ops until SDL_INIT_VIDEO has been initialised, so script
and TTY users can call them safely.

Scrolling and layout
--------------------

Mouse wheel, PageUp/PageDown, Home and End move the Pixel::IO scroll offset;
the prompt stays fixed at the bottom. PIXEL SHELL is pinned top left, the gray
settings button top right, and the session pwd stays in the prompt at the bottom
left. Output is colour-coded: echoed commands are dim, errors are red and
True/False is violet. The '_' cursor blinks through Pixel::Animation (alias of
Pixel::UI::Animation).

Up/Down walk the command history and write the recalled line directly into the
input buffer; Enter then submits that exact text. In a TTY, Pixel::IO decodes
the arrow keys into InputEvent values and _sh() calls ShellView::onInput(). In
SDL, onEvent() converts SDL_KEYDOWN/SDL_TEXTINPUT into the same events. Every
button is a real Pixel::UI::Button object with rounded corners, centered text and
hover states from the UI layer; the shell only supplies their layout and actions.
The settings button opens an overlay in the same pixel buffer. It changes the
theme, font size and blink speed. No second SDL window is created.
Palettes, font sizes and blink speed are also available programmatically:
Pixel::Shell::darkShellPalette(), setFontSize(), setBlinkDuration().

     Pixel::UI::ShellView view(session);   // UI-facing alias
     view.scrollBack(5);                   // show older lines
     view.scrollToBottom();                // newest line visible again
     view.toggleSettings();                // same overlay as the button
     view.tick();                          // blink + hover animation
)help");
}

inline std::vector<std::string> securityTopic() {
    return lines(R"help(
SECURITY - read this first
==========================

Pixel Shell executes real system commands. There is no sandbox, allow list or
virtual filesystem.

  * Non-builtin commands go through /bin/sh -c.
  * Redirection, command substitution and pipes are real.
  * rm, pkill, curl and similar commands can destroy or expose real data.
  * Pixel variables are exported to child commands as environment variables.
  * stderr is merged into stdout; no process output is hidden.

Only run input you trust. The script entry point treats every argument as a
command line, so do not pass untrusted strings to it. When experimenting,
create a scratch directory first:

     mkdir -p ~/pixel-shell-scratch
     cd ~/pixel-shell-scratch

Safe inspection commands include pwd, ls, date, whoami, uname and help.
Destructive commands such as 'rm -rf /' are not blocked; the shell behaves
like a normal terminal.

The shell process never changes the host process's current directory: cd is a
session builtin. Spawned children receive the session directory via chdir().
)help");
}

inline std::vector<std::string> examplesTopic() {
    return lines(R"help(
EXAMPLES - copy and paste
=========================

Inspect the project
-------------------

     pwd
     ls -la
     find . -name '*.hpp' | sort
     grep -R -n "TODO" shell src
     wc -l shell/*.hpp

Build the project
-----------------

     mkdir -p build
     cd build
     cmake .. -G Ninja -DPIXEL_BUILD_BENCHMARKS=ON
     cmake --build . -j2
     ./pixel_shell_test
     ./pixel_shell_bench

Text processing
---------------

     echo "hello world" > greeting.txt
     cat greeting.txt
     cat greeting.txt | grep -i world
     Get-Content greeting.txt | Select-String -Pattern hello

Mixed syntax
------------

     $speed = 60
     if ($speed >= 60 && $speed < 120) {
         echo "fast"
     } else {
         echo "slow"
     }
     Get-Process | grep -i shell
     ls -la | grep src

Clean up
--------

     rm greeting.txt
     clear
     exit
)help");
}

inline std::vector<std::string> commandsTopic() {
    return lines(R"help(
COMMANDS - complete reference
=============================

Builtins (handled by Pixel::Shell)
----------------------------------

     echo [text ...]          print text; expands Pixel variables
     cd [path]                change the session working directory
     pwd                      print the session working directory
     clear                    clear shell scrollback
     help [topic]             show help; 'help all' shows everything
     set name=value           set a Pixel variable
     exit / quit              end the session

Everything else is executed by /bin/sh -c unless it matches an alias below.

Alias                         POSIX command
-----                         -------------
Write-Output                  echo
Write-Host                    echo
Write-Error                   echo to stderr (merged into stdout)
Get-ChildItem                 ls -la
dir                           ls -la
Get-Content                   cat
type                          cat
Set-Location                  cd (builtin)
Get-Location                  pwd (builtin)
New-Item                      mkdir -p or touch
Remove-Item                   rm -r
Copy-Item                     cp -r
Move-Item                     mv
Rename-Item                   mv
Get-Process                   ps -eo pid,comm,pcpu
Stop-Process                  kill or pkill
Select-String                 grep -i
Sort-Object                   sort
Measure-Object                wc
Get-Date                      date
Get-Command                   command -v
Test-Path                     test -e
Where-Object                  grep
Format-Table                  column -t
Out-String                    cat
Get-Item                      ls -ld
Clear-Host                    clear (builtin)
cls                           clear (builtin)
Get-Help                      help (builtin)
man                           help (builtin)

PowerShell parameters
---------------------

-Path, -Name, -Pattern, -ItemType, -Id, -First, -Last, -Tail, -Head,
-Destination, -Force, -Recurse and -CaseSensitive are translated where they
are meaningful. Unknown parameters are passed through verbatim, which makes
diagnostics come from the real tool.

More detail: help bash, help powershell, help files, help text.
)help");
}

inline std::vector<std::string> troubleshootingTopic() {
    return lines(R"help(
TROUBLESHOOTING
===============

"error: command not found"
--------------------------

The real command is not installed or not on PATH. Check with:

     echo $PATH
     command -v <tool>

"error: command exited with status N"
------------------------------------

The process ran but returned a non-zero status. Its output, including stderr,
appears above the error line.

"error: expected '}'" or a "... " prompt that will not finish
--------------------------------------------------------------

Close the open if block with '}' or press Esc to clear the current input line.

"error: unknown command"
------------------------

This comes from the builtin dispatcher only for an empty command. Real
unknown binaries are reported by /bin/sh -c.

Nothing appears in the TTY shell
--------------------------------

Framebuffer entry points need /dev/fb0. Use Session directly for headless
tests:

     Pixel::Shell::Session session;
     session.submit("echo ok");

Typing does nothing in an embedded window
------------------------------------------

Call window.create(), window.addObject(&view), view.startInput() and
window.update() in the loop. ShellView receives keys through Drawable::onEvent().

cd does not change the host application directory
-------------------------------------------------

That is intentional. cd changes Pixel::Shell::Session::workingDirectory and
only spawned children receive it through chdir().
)help");
}

using Topic = std::pair<std::string, std::vector<std::string>>;

inline const std::vector<Topic>& catalog() {
    static const std::vector<Topic> topics {
        {"start", startTopic()},
        {"syntax", syntaxTopic()},
        {"bash", bashTopic()},
        {"powershell", powershellTopic()},
        {"files", filesTopic()},
        {"text", textTopic()},
        {"processes", processesTopic()},
        {"system", systemTopic()},
        {"network", networkTopic()},
        {"git", gitTopic()},
        {"scripts", scriptsTopic()},
        {"io", ioTopic()},
        {"ui", uiTopic()},
        {"security", securityTopic()},
        {"examples", examplesTopic()},
        {"commands", commandsTopic()},
        {"troubleshooting", troubleshootingTopic()}
    };
    return topics;
}

inline std::vector<std::string> topic(const std::string& name) {
    const std::string key = normalize(name);

    if (key.empty() || key == "index" || key == "topics")
        return overview();

    if (key == "all") {
        std::vector<std::string> result = topicList();
        result.push_back("");

        for (const Topic& entry : catalog()) {
            result.push_back("");
            result.insert(
                result.end(),
                entry.second.begin(),
                entry.second.end()
            );
        }

        return result;
    }

    for (const Topic& entry : catalog()) {
        if (entry.first == key)
            return entry.second;
    }

    return {
        "error: no help topic '" + name + "'",
        "Type 'help' for the topic index."
    };
}

inline std::vector<std::string> all() {
    return topic("all");
}

inline std::vector<std::string> search(const std::string& query) {
    const std::string needle = normalize(query);

    if (needle.empty())
        return overview();

    std::vector<std::string> result {
        "Search results for '" + query + "':"
    };

    for (const Topic& entry : catalog()) {
        bool heading = true;

        for (const std::string& line : entry.second) {
            if (!Pixel::IO::containsIgnoreCase(line, needle))
                continue;

            if (heading) {
                result.push_back("");
                result.push_back("[" + entry.first + "]");
                heading = false;
            }

            result.push_back(line);

            if (result.size() >= 200)
                return result;
        }
    }

    if (result.size() == 1)
        result.push_back("No matches. Try 'help commands' or 'help all'.");

    return result;
}

inline const std::vector<std::pair<std::string, std::string>>& commandTopics() {
    static const std::vector<std::pair<std::string, std::string>> aliases {
        {"echo", "bash"}, {"write-output", "bash"}, {"write-host", "bash"},
        {"write-error", "bash"}, {"cd", "files"}, {"set-location", "files"},
        {"pwd", "files"}, {"get-location", "files"}, {"ls", "files"},
        {"dir", "files"}, {"get-childitem", "files"}, {"mkdir", "files"},
        {"new-item", "files"}, {"touch", "files"}, {"rmdir", "files"},
        {"rm", "files"}, {"remove-item", "files"}, {"cp", "files"},
        {"copy-item", "files"}, {"mv", "files"}, {"move-item", "files"},
        {"rename-item", "files"}, {"ln", "files"}, {"file", "files"},
        {"du", "files"}, {"df", "files"}, {"stat", "files"},
        {"cat", "text"}, {"type", "text"}, {"get-content", "text"},
        {"head", "text"}, {"tail", "text"}, {"grep", "text"},
        {"select-string", "text"}, {"sed", "text"}, {"awk", "text"},
        {"cut", "text"}, {"sort", "text"}, {"sort-object", "text"},
        {"uniq", "text"}, {"wc", "text"}, {"measure-object", "text"},
        {"tr", "text"}, {"find", "text"}, {"xargs", "text"},
        {"where-object", "text"}, {"format-table", "text"},
        {"out-string", "text"}, {"get-item", "text"},
        {"ps", "processes"}, {"get-process", "processes"},
        {"top", "processes"}, {"kill", "processes"},
        {"pkill", "processes"}, {"stop-process", "processes"},
        {"jobs", "processes"}, {"sleep", "processes"},
        {"uname", "system"}, {"hostname", "system"}, {"whoami", "system"},
        {"id", "system"}, {"date", "system"}, {"get-date", "system"},
        {"uptime", "system"}, {"env", "system"}, {"printenv", "system"},
        {"set", "system"}, {"which", "system"}, {"get-command", "system"},
        {"command", "system"}, {"lscpu", "system"}, {"free", "system"},
        {"ip", "network"}, {"ping", "network"}, {"dig", "network"},
        {"curl", "network"}, {"wget", "network"}, {"ssh", "network"},
        {"scp", "network"}, {"ss", "network"}, {"netstat", "network"},
        {"git", "git"}, {"sh", "scripts"}, {"bash", "scripts"},
        {"help", "commands"}, {"get-help", "commands"}, {"man", "commands"},
        {"clear", "commands"}, {"cls", "commands"},
        {"exit", "commands"}, {"quit", "commands"}
    };
    return aliases;
}

inline std::vector<std::string> commandHelp(const std::string& name) {
    const std::string key = normalize(name);

    for (const auto& entry : commandTopics()) {
        if (entry.first == key)
            return topic(entry.second);
    }

    return search(key);
}

} // namespace Pixel::Shell::Help

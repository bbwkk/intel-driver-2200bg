Put the log bundles collected on the test laptop here.

On the Acer Aspire 1640 run collect-logs.bat from the driver package; it
creates a folder with systeminfo, bcdedit, BugCheck events (Event ID 1001),
pnputil output, the iwi2200 service configuration, the diagnostics output and,
if dbgview.exe sits next to the script, the kernel DbgPrint log.

A regression test is written from these logs before any fix, see AGENTS.md.

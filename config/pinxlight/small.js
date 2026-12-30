// Below 2.5 GB of RAM. Sites then share one process, which saves a lot but
// keeps them apart less well; set these back in about:config if you prefer.
user_pref("fission.autostart", false);
user_pref("dom.ipc.processCount", 1);
user_pref("dom.ipc.processCount.webIsolated", 1);
user_pref("browser.sessionhistory.max_total_viewers", 0);

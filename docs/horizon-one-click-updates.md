# Horizon 0.8.4 updater improvements

Included in 0.8.4. Older installed applications gain this behavior after updating.

Horizon releases contain cumulative app and graphics updates. An older client
can update directly to the newest stable release without installing intermediate
versions. The update action refreshes release metadata before downloading and
again before applying. A release arriving during the download is included in the
same action. Downloads retain their size, SHA-256 and bundle checks. Repeated
release changes have a bounded retry limit; failures leave downloaded files
available for retry instead of installing a withdrawn or stale selection.

The Update to latest button downloads and applies the verified result without a
second Apply click. Already-installed graphics retain their Lite or Full edition;
absent graphics remain uninstalled.

The receiving updater initially displays that it is restoring the selected AO
folder. Once the handoff is validated, it shows that folder before app setup
begins, without opening settings or triggering migrations. The final restart also
passes the folder explicitly. A failed graphics update refreshes the displayed
installation state using the retained folder.

Regression checks cover a stale notification, publication during download,
failed rechecks, withdrawal, continuous releases, one-click handoff, folder
display during installation and explicit folder propagation on restart. They use
isolated fixtures; no reports, real installs or network downloads are performed.

Validation passed: 62 update checks, 7 oneClick checks, 173 existingInstalls checks.

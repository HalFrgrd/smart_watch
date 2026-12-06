import 'dart:async';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../services/hasio_ble_service.dart';
import '../services/telemetry_upload_service.dart';
import '../theme/app_theme.dart';
import 'telemetry_screen.dart';

class TelemetrySettingsScreen extends StatefulWidget {
  final HasioBleService ble;
  final TelemetryUploadService upload;

  const TelemetrySettingsScreen({
    super.key,
    required this.ble,
    required this.upload,
  });

  @override
  State<TelemetrySettingsScreen> createState() =>
      _TelemetrySettingsScreenState();
}

class _TelemetrySettingsScreenState extends State<TelemetrySettingsScreen> {
  bool _testingConnection = false;
  bool _exporting = false;
  Timer? _ticker;

  HasioBleService get ble => widget.ble;
  TelemetryUploadService get upload => widget.upload;

  @override
  void initState() {
    super.initState();
    _ticker = Timer.periodic(const Duration(seconds: 15), (_) {
      if (mounted) setState(() {});
    });
  }

  @override
  void dispose() {
    _ticker?.cancel();
    super.dispose();
  }

  static String _formatBytes(int bytes) {
    if (bytes < 1024) return '$bytes B';
    if (bytes < 1024 * 1024) {
      return '${(bytes / 1024.0).toStringAsFixed(1)} KB';
    }
    return '${(bytes / (1024.0 * 1024.0)).toStringAsFixed(2)} MB';
  }

  static String _formatNextWindow(DateTime now, DateTime target) {
    final diff = target.difference(now);
    if (diff.inSeconds <= 0) return 'Due on next watch sync';
    if (diff.inMinutes < 60) return 'in ${diff.inMinutes}m';
    final h = diff.inHours;
    final m = diff.inMinutes % 60;
    return 'in ${h}h ${m}m';
  }

  Future<void> _showServerUrlDialog() async {
    final ctrl = TextEditingController(text: upload.serverUrl);
    String? errText;

    final saved = await showDialog<String>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDialogState) => AlertDialog(
          title: const Text('Telemetry Server URL'),
          content: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              const Text(
                'Base URL of your Tailscale or HTTPS telemetry receiver (without /v1/hssf/...).',
                style: TextStyle(fontSize: 13, color: WatchTheme.textMuted),
              ),
              const SizedBox(height: 12),
              TextField(
                controller: ctrl,
                keyboardType: TextInputType.url,
                autocorrect: false,
                enableSuggestions: false,
                decoration: InputDecoration(
                  labelText: 'Server URL',
                  hintText: 'http://100.x.y.z:8450',
                  errorText: errText,
                  border: const OutlineInputBorder(),
                  suffixIcon: IconButton(
                    tooltip: 'Paste from clipboard',
                    icon: const Icon(Icons.content_paste),
                    onPressed: () async {
                      final data = await Clipboard.getData(Clipboard.kTextPlain);
                      final txt = data?.text?.trim() ?? '';
                      if (txt.isNotEmpty) {
                        ctrl.text = txt;
                        setDialogState(() => errText = null);
                      }
                    },
                  ),
                ),
                onChanged: (_) {
                  if (errText != null) setDialogState(() => errText = null);
                },
              ),
            ],
          ),
          actions: [
            if (upload.hasServerUrl)
              TextButton(
                onPressed: () => Navigator.of(ctx).pop(''),
                child: const Text(
                  'Clear',
                  style: TextStyle(color: WatchTheme.alertRed),
                ),
              ),
            TextButton(
              onPressed: () => Navigator.of(ctx).pop(null),
              child: const Text('Cancel'),
            ),
            FilledButton(
              onPressed: () {
                final v = TelemetryUploadService.validateServerUrl(ctrl.text);
                if (v != null) {
                  setDialogState(() => errText = v);
                  return;
                }
                Navigator.of(ctx).pop(
                  TelemetryUploadService.normalizeServerUrl(ctrl.text),
                );
              },
              child: const Text('Save'),
            ),
          ],
        ),
      ),
    );
    ctrl.dispose();

    if (saved != null) {
      await upload.setServerUrl(saved);
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text(
              saved.isEmpty
                  ? 'Telemetry server URL cleared'
                  : 'Server URL saved',
            ),
          ),
        );
      }
    }
  }

  Future<void> _showBearerTokenDialog() async {
    final ctrl = TextEditingController();
    bool obscure = true;

    final saved = await showDialog<String>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDialogState) {
          final wc = TelemetryUploadService.passphraseWordCount(ctrl.text);
          final helperText = ctrl.text.trim().isEmpty
              ? 'Spaces or hyphens between the 8 words are both accepted'
              : (wc != null
                  ? (wc == 8
                      ? '8 words detected'
                      : '$wc words detected (expected 8 words)')
                  : 'Opaque token');

          return AlertDialog(
            title: const Text('Bearer Token'),
            content: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text(
                  'Stored encrypted in Android Keystore. Enter or paste your 8-word bearer token.',
                  style: TextStyle(fontSize: 13, color: WatchTheme.textMuted),
                ),
                const SizedBox(height: 12),
                TextField(
                  controller: ctrl,
                  obscureText: obscure,
                  autocorrect: false,
                  enableSuggestions: false,
                  maxLines: obscure ? 1 : 2,
                  decoration: InputDecoration(
                    labelText: '8-word bearer token',
                    helperText: helperText,
                    border: const OutlineInputBorder(),
                    suffixIcon: Row(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        IconButton(
                          tooltip: obscure ? 'Show token' : 'Hide token',
                          icon: Icon(
                            obscure
                                ? Icons.visibility_outlined
                                : Icons.visibility_off_outlined,
                          ),
                          onPressed: () =>
                              setDialogState(() => obscure = !obscure),
                        ),
                        IconButton(
                          tooltip: 'Paste from clipboard',
                          icon: const Icon(Icons.content_paste),
                          onPressed: () async {
                            final data = await Clipboard.getData(
                              Clipboard.kTextPlain,
                            );
                            final txt = data?.text?.trim() ?? '';
                            if (txt.isNotEmpty) {
                              ctrl.text = txt;
                              setDialogState(() {});
                            }
                          },
                        ),
                      ],
                    ),
                  ),
                  onChanged: (_) => setDialogState(() {}),
                ),
              ],
            ),
            actions: [
              if (upload.hasBearerToken)
                TextButton(
                  onPressed: () => Navigator.of(ctx).pop(''),
                  child: const Text(
                    'Clear',
                    style: TextStyle(color: WatchTheme.alertRed),
                  ),
                ),
              TextButton(
                onPressed: () => Navigator.of(ctx).pop(null),
                child: const Text('Cancel'),
              ),
              FilledButton(
                onPressed: () => Navigator.of(ctx).pop(ctrl.text.trim()),
                child: const Text('Save'),
              ),
            ],
          );
        },
      ),
    );
    ctrl.dispose();

    if (saved != null) {
      await upload.setBearerToken(saved);
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text(
              saved.isEmpty
                  ? 'Bearer token cleared from Keystore'
                  : 'Bearer token saved in Android Keystore',
            ),
          ),
        );
      }
    }
  }

  Future<void> _handleTestConnection() async {
    if (_testingConnection || upload.uploading) return;
    setState(() => _testingConnection = true);
    try {
      final res = await upload.testConnection();
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text(res.message),
          backgroundColor:
              res.ok ? WatchTheme.statusGreen : WatchTheme.alertRed,
          duration: const Duration(seconds: 3),
        ),
      );
    } finally {
      if (mounted) setState(() => _testingConnection = false);
    }
  }

  Future<void> _handleUploadNow() async {
    if (upload.uploading) return;
    final res = await upload.uploadPendingSegments(
      ble.hssfSegments,
      manual: true,
    );
    if (!mounted) return;
    if (res.failedSegments > 0) {
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text(
            res.errorMessage ?? 'Upload failed (${res.failedSegments} errors)',
          ),
          backgroundColor: WatchTheme.alertRed,
          duration: const Duration(seconds: 4),
        ),
      );
    } else if (res.segmentsUploaded == 0) {
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text(
            'All ${res.segmentsAlreadySynced} HSSF segments are already synced',
          ),
          duration: const Duration(seconds: 3),
        ),
      );
    } else {
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text(
            'Uploaded ${res.segmentsUploaded} segment(s) (${_formatBytes(res.bytesSent)})',
          ),
          backgroundColor: WatchTheme.statusGreen,
          duration: const Duration(seconds: 3),
        ),
      );
    }
  }

  Future<void> _handleExportHssf() async {
    if (_exporting) return;
    setState(() => _exporting = true);
    try {
      final res = await ble.exportHssfArchiveToDownloads();
      if (!mounted) return;
      if (res != null) {
        final fname = res['fileName'] ?? 'Hasio_HSSF.zip';
        final cnt = res['fileCount'] ?? 0;
        final zipBytes = (res['zipBytes'] as num?)?.toInt() ?? 0;
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text(
              'Saved $cnt .hssf files (${_formatBytes(zipBytes)}) to Downloads/$fname',
            ),
            duration: const Duration(seconds: 4),
          ),
        );
      }
    } catch (e) {
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text('Export failed: $e'),
          backgroundColor: WatchTheme.alertRed,
        ),
      );
    } finally {
      if (mounted) setState(() => _exporting = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: Listenable.merge([ble, upload]),
      builder: (context, _) {
        final now = DateTime.now();
        final segs = ble.hssfSegments;
        final validCount = segs.where((s) => s.crcValid && s.byteSize > 0).length;
        final stats = upload.summarizeSegments(segs);
        final syncingWatch = ble.syncInProgress;
        final uploading = upload.uploading;

        final String statusTitle;
        final String statusSub;
        final Color statusColor;
        final IconData statusIcon;

        if (!upload.isConfigured) {
          statusTitle = 'Remote upload not configured';
          statusSub = 'Set server URL and 8-word bearer token below';
          statusColor = WatchTheme.textMuted;
          statusIcon = Icons.cloud_off_outlined;
        } else if (uploading) {
          statusTitle = upload.uploadProgressLabel.isNotEmpty
              ? upload.uploadProgressLabel
              : 'Uploading telemetry...';
          statusSub = 'Incremental tail-byte sync active';
          statusColor = WatchTheme.plotBlue;
          statusIcon = Icons.cloud_upload_outlined;
        } else if (upload.lastError != null) {
          statusTitle = 'Last upload failed';
          statusSub = upload.lastError!;
          statusColor = WatchTheme.alertRed;
          statusIcon = Icons.cloud_off_outlined;
        } else if (stats.pendingCount == 0 && validCount > 0) {
          statusTitle = 'All $validCount segments synced';
          final ago = upload.lastUploadAt != null
              ? 'Last upload: ${formatRelativeTimeAgo(now, upload.lastUploadAt!)}'
              : 'Up to date';
          statusSub = ago;
          statusColor = WatchTheme.statusGreen;
          statusIcon = Icons.cloud_done_outlined;
        } else {
          statusTitle = stats.pendingCount > 0
              ? '${stats.pendingCount} segment(s) pending (${_formatBytes(stats.pendingBytes)})'
              : 'Ready to upload';
          final parts = <String>[
            '${stats.syncedCount}/$validCount synced',
            if (upload.lastUploadAt != null)
              'Last: ${formatRelativeTimeAgo(now, upload.lastUploadAt!)}',
            if (upload.nextAutoUploadAt != null)
              'Next auto: ${_formatNextWindow(now, upload.nextAutoUploadAt!)}',
          ];
          statusSub = parts.join(' · ');
          statusColor = WatchTheme.plotBlue;
          statusIcon = Icons.cloud_queue_outlined;
        }

        return Scaffold(
          appBar: AppBar(title: const Text('Telemetry Settings')),
          body: ListView(
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 28),
            children: [
              const SettingsSectionHeader('Remote Telemetry Upload'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: CircleAvatar(
                        backgroundColor: statusColor.withValues(alpha: 0.12),
                        foregroundColor: statusColor,
                        child: uploading
                            ? const SizedBox(
                                width: 18,
                                height: 18,
                                child: CircularProgressIndicator(
                                  strokeWidth: 2,
                                ),
                              )
                            : Icon(statusIcon),
                      ),
                      title: Text(statusTitle),
                      subtitle: Text(statusSub),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: const Icon(
                        Icons.link_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Server URL'),
                      subtitle: Text(
                        upload.hasServerUrl ? upload.serverUrl : 'Not set',
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        style: WatchTheme.monoMicro(
                          fontSize: 13.5,
                          color: upload.hasServerUrl
                              ? WatchTheme.textMuted
                              : WatchTheme.textDim,
                          monospace: upload.hasServerUrl,
                        ),
                      ),
                      trailing: OutlinedButton(
                        onPressed: uploading ? null : _showServerUrlDialog,
                        child: Text(upload.hasServerUrl ? 'Edit' : 'Set'),
                      ),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: const Icon(
                        Icons.vpn_key_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Bearer Token'),
                      subtitle: Text(
                        upload.maskedBearerToken,
                        style: WatchTheme.monoMicro(
                          fontSize: 13.5,
                          color: upload.hasBearerToken
                              ? WatchTheme.textMuted
                              : WatchTheme.textDim,
                          monospace: true,
                        ),
                      ),
                      trailing: OutlinedButton(
                        onPressed: uploading ? null : _showBearerTokenDialog,
                        child: Text(upload.hasBearerToken ? 'Edit' : 'Paste'),
                      ),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    SwitchListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 2,
                      ),
                      secondary: const Icon(
                        Icons.schedule_send_outlined,
                        color: WatchTheme.plotBlue,
                      ),
                      title: const Text('Auto-upload every 3 hours'),
                      subtitle: const Text(
                        'Upload new HSSF bytes after watch sync (throttled to ~3h)',
                      ),
                      value: upload.autoUploadEnabled,
                      onChanged: upload.setAutoUploadEnabled,
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    Padding(
                      padding: const EdgeInsets.fromLTRB(16, 10, 16, 14),
                      child: Row(
                        children: [
                          Expanded(
                            child: OutlinedButton.icon(
                              onPressed: (!upload.isConfigured ||
                                      _testingConnection ||
                                      uploading)
                                  ? null
                                  : _handleTestConnection,
                              icon: _testingConnection
                                  ? const SizedBox(
                                      width: 15,
                                      height: 15,
                                      child: CircularProgressIndicator(
                                        strokeWidth: 2,
                                      ),
                                    )
                                  : const Icon(
                                      Icons.wifi_tethering_outlined,
                                      size: 18,
                                    ),
                              label: const Text('Test'),
                            ),
                          ),
                          const SizedBox(width: 10),
                          Expanded(
                            child: FilledButton.tonalIcon(
                              onPressed: (!upload.isConfigured || uploading)
                                  ? null
                                  : _handleUploadNow,
                              icon: uploading
                                  ? const SizedBox(
                                      width: 15,
                                      height: 15,
                                      child: CircularProgressIndicator(
                                        strokeWidth: 2,
                                      ),
                                    )
                                  : const Icon(
                                      Icons.cloud_upload_outlined,
                                      size: 18,
                                    ),
                              label: Text(
                                uploading ? 'Uploading' : 'Upload Now',
                              ),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              const SettingsSectionHeader('Watch Sync & Export'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: const Icon(
                        Icons.download_outlined,
                        color: WatchTheme.plotBlue,
                      ),
                      title: const Text('Full Sync from Watch'),
                      subtitle: Text(
                        syncingWatch
                            ? ble.syncProgressLabel
                            : 'Re-download all .hssf segments from watch flash',
                      ),
                      trailing: OutlinedButton(
                        onPressed: (!ble.isConnected || syncingWatch)
                            ? null
                            : () => ble.syncLogsIncremental(fullResync: true),
                        child: Text(syncingWatch ? 'Syncing' : 'Full Sync'),
                      ),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: const Icon(
                        Icons.archive_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Export .hssf Archive'),
                      subtitle: Text(
                        segs.isNotEmpty
                            ? 'Save ${segs.length} segments (${_formatBytes(ble.hssfTotalBytes)}) as .zip to Downloads'
                            : 'No local .hssf segments to export',
                      ),
                      trailing: OutlinedButton(
                        onPressed: (segs.isEmpty || _exporting)
                            ? null
                            : _handleExportHssf,
                        child: _exporting
                            ? const SizedBox(
                                width: 15,
                                height: 15,
                                child: CircularProgressIndicator(
                                  strokeWidth: 2,
                                ),
                              )
                            : const Text('Export'),
                      ),
                    ),
                  ],
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}

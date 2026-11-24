import 'package:flutter/material.dart';
import '../models/hasio_models.dart';
import '../services/hasio_ble_service.dart';
import '../theme/app_theme.dart';

class NotificationSettingsScreen extends StatefulWidget {
  final HasioBleService ble;

  const NotificationSettingsScreen({super.key, required this.ble});

  @override
  State<NotificationSettingsScreen> createState() =>
      _NotificationSettingsScreenState();
}

class _NotificationSettingsScreenState
    extends State<NotificationSettingsScreen> {
  final TextEditingController _searchController = TextEditingController();
  String _searchQuery = '';

  HasioBleService get ble => widget.ble;

  @override
  void initState() {
    super.initState();
    ble.loadNotifiableApps();
  }

  @override
  void dispose() {
    _searchController.dispose();
    super.dispose();
  }

  String _formatMinutes(int totalMinutes) {
    final m = totalMinutes % 1440;
    final h = m ~/ 60;
    final min = m % 60;
    return '${h.toString().padLeft(2, '0')}:${min.toString().padLeft(2, '0')}';
  }

  Future<void> _pickQuietTime({required bool isStart}) async {
    final currentMin = isStart ? ble.quietStartMinutes : ble.quietEndMinutes;
    final initial = TimeOfDay(
      hour: (currentMin ~/ 60) % 24,
      minute: currentMin % 60,
    );
    final picked = await showTimePicker(
      context: context,
      initialTime: initial,
      helpText: isStart ? 'Quiet period start time' : 'Quiet period end time',
    );
    if (picked == null) return;
    final newMin = picked.hour * 60 + picked.minute;
    if (isStart) {
      await ble.setQuietHours(startMinutes: newMin);
    } else {
      await ble.setQuietHours(endMinutes: newMin);
    }
  }

  static bool _isRecommendedApp(HasioInstalledApp app) {
    final pkg = app.packageName.toLowerCase();
    final name = app.name.toLowerCase();

    // Phone / Dialer / Calls
    if (pkg.contains('dialer') ||
        pkg == 'com.android.phone' ||
        pkg == 'com.android.server.telecom' ||
        pkg.contains('incallui') ||
        pkg == 'com.truecaller' ||
        name == 'phone') {
      return true;
    }

    // SMS / Messages
    if (pkg == 'com.google.android.apps.messaging' ||
        pkg == 'com.android.mms' ||
        pkg == 'com.samsung.android.messaging' ||
        pkg.contains('textra') ||
        name == 'messages') {
      return true;
    }

    // Instant Messaging & Chat
    const chatMatches = [
      'com.whatsapp',
      'org.telegram',
      'org.thunderdog.challegram',
      'org.thoughtcrime.securesms', // Signal
      'com.facebook.orca', // Messenger
      'com.discord',
      'com.slack',
      'com.microsoft.teams',
      'com.google.android.apps.dynamite', // Google Chat
      'com.viber.voip',
      'jp.naver.line.android',
      'com.tencent.mm', // WeChat
      'com.snapchat.android',
      'io.element.android',
      'im.vector.app',
      'com.wire',
    ];
    for (final m in chatMatches) {
      if (pkg.startsWith(m)) return true;
    }

    // Email, Calendar, Alarms, Navigation & Transit
    const essentialMatches = [
      'com.google.android.gm', // Gmail
      'com.microsoft.office.outlook',
      'ch.protonmail.android',
      'com.fsck.k9',
      'net.thunderbird.android',
      'com.fastmail',
      'com.readdle.spark',
      'com.google.android.calendar',
      'com.samsung.android.calendar',
      'com.android.calendar',
      'ch.proton.calendar',
      'com.google.android.deskclock',
      'com.android.deskclock',
      'com.sec.android.app.clockpackage',
      'com.google.android.apps.maps', // Google Maps
      'com.citymapper', // Citymapper
      'com.ubercab', // Uber & Uber Eats
      'com.waze', // Waze
      'com.hasio.hasio_companion',
    ];
    for (final m in essentialMatches) {
      if (pkg == m || pkg.startsWith('$m.')) return true;
    }

    return false;
  }

  static int _byNameAsc(HasioInstalledApp a, HasioInstalledApp b) =>
      a.name.toLowerCase().compareTo(b.name.toLowerCase());

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: ble,
      builder: (context, _) {
        final allApps = ble.installedNotifApps;
        final query = _searchQuery.trim().toLowerCase();
        final filteredApps = query.isEmpty
            ? allApps
            : allApps
                .where(
                  (a) =>
                      a.name.toLowerCase().contains(query) ||
                      a.packageName.toLowerCase().contains(query),
                )
                .toList();
        final enabledCount = allApps
            .where((a) => ble.isAppNotifEnabled(a.packageName))
            .length;
        final quietActiveNow = ble.isQuietHoursActiveNow;

        final enabledApps = <HasioInstalledApp>[];
        final recommendedApps = <HasioInstalledApp>[];
        final otherApps = <HasioInstalledApp>[];

        for (final app in filteredApps) {
          if (ble.isAppNotifEnabled(app.packageName)) {
            enabledApps.add(app);
          } else if (_isRecommendedApp(app)) {
            recommendedApps.add(app);
          } else {
            otherApps.add(app);
          }
        }
        enabledApps.sort(_byNameAsc);
        recommendedApps.sort(_byNameAsc);
        otherApps.sort(_byNameAsc);

        return Scaffold(
          appBar: AppBar(
            title: const Text('Notification Settings'),
            actions: [
              IconButton(
                tooltip: 'Refresh app list',
                onPressed: ble.loadingNotifApps
                    ? null
                    : () => ble.loadNotifiableApps(forceRefresh: true),
                icon: const Icon(Icons.refresh),
              ),
            ],
          ),
          body: CustomScrollView(
            slivers: [
              SliverPadding(
                padding: const EdgeInsets.fromLTRB(16, 4, 16, 0),
                sliver: SliverList(
                  delegate: SliverChildListDelegate([
                    const SettingsSectionHeader('Quiet Period (Silent Beeps)'),
                    SettingsGroupCard(
                      child: Column(
                        children: [
                          SwitchListTile(
                            contentPadding: const EdgeInsets.symmetric(
                              horizontal: 18,
                              vertical: 4,
                            ),
                            secondary: CircleAvatar(
                              backgroundColor: quietActiveNow
                                  ? const Color(0xFFD3E3FD)
                                  : WatchTheme.surfaceSubtle,
                              foregroundColor: quietActiveNow
                                  ? WatchTheme.plotBlue
                                  : WatchTheme.textMuted,
                              child: const Icon(Icons.bedtime_outlined),
                            ),
                            title: const Text('Silence watch beeps'),
                            subtitle: Text(
                              quietActiveNow
                                  ? 'Active now — watch shows notifications silently'
                                  : 'Notifications still show on screen without beeping',
                              style: quietActiveNow
                                  ? const TextStyle(
                                      color: WatchTheme.plotBlue,
                                      fontWeight: FontWeight.w500,
                                    )
                                  : null,
                            ),
                            value: ble.quietHoursEnabled,
                            onChanged: (v) => ble.setQuietHours(enabled: v),
                          ),
                          const Divider(indent: 18, endIndent: 18),
                          ListTile(
                            enabled: ble.quietHoursEnabled,
                            contentPadding: const EdgeInsets.symmetric(
                              horizontal: 18,
                              vertical: 2,
                            ),
                            leading: const Icon(Icons.nightlight_outlined),
                            title: const Text('Start time'),
                            trailing: Row(
                              mainAxisSize: MainAxisSize.min,
                              children: [
                                Text(
                                  _formatMinutes(ble.quietStartMinutes),
                                  style: TextStyle(
                                    fontSize: 16,
                                    fontWeight: FontWeight.w600,
                                    color: ble.quietHoursEnabled
                                        ? WatchTheme.plotBlue
                                        : WatchTheme.textMuted,
                                  ),
                                ),
                                const SizedBox(width: 4),
                                const Icon(Icons.chevron_right),
                              ],
                            ),
                            onTap: ble.quietHoursEnabled
                                ? () => _pickQuietTime(isStart: true)
                                : null,
                          ),
                          const Divider(indent: 18, endIndent: 18),
                          ListTile(
                            enabled: ble.quietHoursEnabled,
                            contentPadding: const EdgeInsets.symmetric(
                              horizontal: 18,
                              vertical: 2,
                            ),
                            leading: const Icon(Icons.wb_sunny_outlined),
                            title: const Text('End time'),
                            trailing: Row(
                              mainAxisSize: MainAxisSize.min,
                              children: [
                                Text(
                                  _formatMinutes(ble.quietEndMinutes),
                                  style: TextStyle(
                                    fontSize: 16,
                                    fontWeight: FontWeight.w600,
                                    color: ble.quietHoursEnabled
                                        ? WatchTheme.plotBlue
                                        : WatchTheme.textMuted,
                                  ),
                                ),
                                const SizedBox(width: 4),
                                const Icon(Icons.chevron_right),
                              ],
                            ),
                            onTap: ble.quietHoursEnabled
                                ? () => _pickQuietTime(isStart: false)
                                : null,
                          ),
                        ],
                      ),
                    ),
                    const SettingsSectionHeader('App Notifications'),
                    SettingsGroupCard(
                      padding: const EdgeInsets.fromLTRB(16, 14, 16, 14),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            allApps.isEmpty && ble.loadingNotifApps
                                ? 'Scanning installed apps...'
                                : '$enabledCount of ${allApps.length} apps enabled · New apps disabled by default',
                            style: const TextStyle(
                              fontSize: 13.5,
                              color: WatchTheme.textMuted,
                            ),
                          ),
                          const SizedBox(height: 12),
                          Row(
                            children: [
                              Expanded(
                                child: OutlinedButton.icon(
                                  onPressed: allApps.isEmpty
                                      ? null
                                      : ble.muteAllNotifApps,
                                  icon: const Icon(
                                    Icons.notifications_off_outlined,
                                    size: 18,
                                  ),
                                  label: const Text('Mute All'),
                                ),
                              ),
                              const SizedBox(width: 10),
                              Expanded(
                                child: FilledButton.tonalIcon(
                                  onPressed: allApps.isEmpty
                                      ? null
                                      : ble.enableAllNotifApps,
                                  icon: const Icon(
                                    Icons.notifications_active_outlined,
                                    size: 18,
                                  ),
                                  label: const Text('Enable All'),
                                ),
                              ),
                            ],
                          ),
                          const SizedBox(height: 12),
                          TextField(
                            controller: _searchController,
                            decoration: InputDecoration(
                              hintText: 'Search apps...',
                              prefixIcon: const Icon(Icons.search, size: 20),
                              suffixIcon: _searchQuery.isNotEmpty
                                  ? IconButton(
                                      icon: const Icon(Icons.close, size: 18),
                                      onPressed: () {
                                        _searchController.clear();
                                        setState(() => _searchQuery = '');
                                      },
                                    )
                                  : null,
                              isDense: true,
                              filled: true,
                              fillColor: WatchTheme.surfaceSubtle,
                              border: OutlineInputBorder(
                                borderRadius: BorderRadius.circular(14),
                                borderSide: BorderSide.none,
                              ),
                              contentPadding: const EdgeInsets.symmetric(
                                horizontal: 14,
                                vertical: 10,
                              ),
                            ),
                            onChanged: (v) => setState(() => _searchQuery = v),
                          ),
                        ],
                      ),
                    ),
                    const SizedBox(height: 10),
                  ]),
                ),
              ),
              if (ble.loadingNotifApps && allApps.isEmpty)
                const SliverFillRemaining(
                  hasScrollBody: false,
                  child: Center(
                    child: Padding(
                      padding: EdgeInsets.all(32),
                      child: CircularProgressIndicator(),
                    ),
                  ),
                )
              else if (filteredApps.isEmpty)
                const SliverToBoxAdapter(
                  child: Padding(
                    padding: EdgeInsets.symmetric(horizontal: 24, vertical: 32),
                    child: Center(
                      child: Text(
                        'No matching apps found',
                        style: TextStyle(color: WatchTheme.textMuted),
                      ),
                    ),
                  ),
                )
              else ...[
                if (enabledApps.isNotEmpty) ...[
                  _buildGroupHeaderSliver('Enabled (${enabledApps.length})'),
                  _buildAppGroupSliver(enabledApps),
                ],
                if (recommendedApps.isNotEmpty) ...[
                  _buildGroupHeaderSliver(
                    'Recommended (${recommendedApps.length})',
                  ),
                  _buildAppGroupSliver(recommendedApps),
                ],
                if (otherApps.isNotEmpty) ...[
                  _buildGroupHeaderSliver('Other Apps (${otherApps.length})'),
                  _buildAppGroupSliver(otherApps),
                ],
                const SliverToBoxAdapter(child: SizedBox(height: 24)),
              ],
            ],
          ),
        );
      },
    );
  }

  Widget _buildGroupHeaderSliver(String title) {
    return SliverToBoxAdapter(
      child: Padding(
        padding: const EdgeInsets.fromLTRB(16, 4, 16, 0),
        child: SettingsSectionHeader(title),
      ),
    );
  }

  Widget _buildAppGroupSliver(List<HasioInstalledApp> apps) {
    return SliverPadding(
      padding: const EdgeInsets.fromLTRB(16, 0, 16, 6),
      sliver: SliverList.builder(
        itemCount: apps.length,
        itemBuilder: (context, index) {
          final app = apps[index];
          return _buildAppRow(
            app,
            isFirst: index == 0,
            isLast: index == apps.length - 1,
          );
        },
      ),
    );
  }

  Widget _buildAppRow(
    HasioInstalledApp app, {
    required bool isFirst,
    required bool isLast,
  }) {
    final enabled = ble.isAppNotifEnabled(app.packageName);
    final radius = BorderRadius.vertical(
      top: isFirst ? const Radius.circular(24) : Radius.zero,
      bottom: isLast ? const Radius.circular(24) : Radius.zero,
    );

    return Material(
      color: WatchTheme.surface,
      borderRadius: radius,
      clipBehavior: Clip.antiAlias,
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          SwitchListTile(
            contentPadding: const EdgeInsets.symmetric(
              horizontal: 16,
              vertical: 2,
            ),
            secondary: _buildAppIcon(app),
            title: Text(
              app.name,
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
            ),
            subtitle: Text(
              app.packageName,
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
              style: const TextStyle(
                fontSize: 12.5,
                color: WatchTheme.textMuted,
              ),
            ),
            value: enabled,
            onChanged: (v) => ble.setAppNotifEnabled(app.packageName, v),
          ),
          if (!isLast) const Divider(indent: 68, endIndent: 16, height: 1),
        ],
      ),
    );
  }

  Widget _buildAppIcon(HasioInstalledApp app) {
    final bytes = app.iconBytes;
    if (bytes != null && bytes.isNotEmpty) {
      return ClipRRect(
        borderRadius: BorderRadius.circular(10),
        child: Image.memory(
          bytes,
          width: 36,
          height: 36,
          fit: BoxFit.cover,
          gaplessPlayback: true,
        ),
      );
    }
    return const CircleAvatar(
      radius: 18,
      backgroundColor: WatchTheme.surfaceSubtle,
      foregroundColor: WatchTheme.textMuted,
      child: Icon(Icons.apps, size: 20),
    );
  }
}

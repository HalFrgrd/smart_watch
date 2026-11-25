import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../services/hasio_weather_service.dart';
import '../theme/app_theme.dart';

class WeatherSettingsScreen extends StatefulWidget {
  final HasioWeatherService weather;

  const WeatherSettingsScreen({super.key, required this.weather});

  @override
  State<WeatherSettingsScreen> createState() => _WeatherSettingsScreenState();
}

class _WeatherSettingsScreenState extends State<WeatherSettingsScreen> {
  HasioWeatherService get weather => widget.weather;

  String _formatAgo(DateTime now, DateTime past) {
    final sec = now.difference(past).inSeconds.clamp(0, 9999999);
    if (sec < 60) {
      return '${sec}s ago';
    } else if (sec < 3600) {
      return '${sec ~/ 60}m ${sec % 60}s ago';
    } else {
      final min = sec ~/ 60;
      return '${min ~/ 60}h ${min % 60}m ago';
    }
  }

  Future<void> _showApiKeyDialog({
    required String title,
    required String hint,
    required bool hasExisting,
    required Future<void> Function(String) onSave,
  }) async {
    final ctrl = TextEditingController();
    final saved = await showDialog<String>(
      context: context,
      builder: (ctx) {
        return AlertDialog(
          title: Text(title),
          content: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              const Text(
                'Stored encrypted in Android Keystore. Only the first 2 characters are ever displayed.',
                style: TextStyle(fontSize: 13, color: WatchTheme.textMuted),
              ),
              const SizedBox(height: 12),
              TextField(
                controller: ctrl,
                obscureText: true,
                autocorrect: false,
                enableSuggestions: false,
                decoration: InputDecoration(
                  labelText: hint,
                  border: const OutlineInputBorder(),
                  suffixIcon: IconButton(
                    tooltip: 'Paste from clipboard',
                    icon: const Icon(Icons.content_paste),
                    onPressed: () async {
                      final data = await Clipboard.getData(Clipboard.kTextPlain);
                      final txt = data?.text?.trim() ?? '';
                      if (txt.isNotEmpty) {
                        ctrl.text = txt;
                      }
                    },
                  ),
                ),
              ),
            ],
          ),
          actions: [
            if (hasExisting)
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
    );
    ctrl.dispose();

    if (saved != null) {
      await onSave(saved);
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text(
              saved.isEmpty
                  ? '$title cleared from Keystore'
                  : '$title saved in Android Keystore',
            ),
          ),
        );
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: weather,
      builder: (context, _) {
        final now = DateTime.now();
        final next = weather.nextScheduledPush;
        final isToday = next.year == now.year &&
            next.month == now.month &&
            next.day == now.day;
        final nextHhMm =
            '${next.hour.toString().padLeft(2, '0')}:${next.minute.toString().padLeft(2, '0')}';
        final nextStr = '${isToday ? "Today" : "Tomorrow"} $nextHhMm';
        final pushedStr = weather.lastWatchPushAt != null
            ? ' • Sent ${_formatAgo(now, weather.lastWatchPushAt!)}'
            : '';

        return Scaffold(
          appBar: AppBar(title: const Text('Weather Settings')),
          body: ListView(
            padding: const EdgeInsets.fromLTRB(16, 4, 16, 28),
            children: [
              const SettingsSectionHeader('Schedule'),
              SettingsGroupCard(
                child: ListTile(
                  contentPadding: const EdgeInsets.symmetric(
                    horizontal: 18,
                    vertical: 4,
                  ),
                  leading: const Icon(
                    Icons.schedule_outlined,
                    color: WatchTheme.plotBlue,
                  ),
                  title: const Text('Auto-Send to Watch'),
                  subtitle: Text('Every 2 hours • Next: $nextStr$pushedStr'),
                ),
              ),
              const SettingsSectionHeader('Location'),
              SettingsGroupCard(
                child: ListTile(
                  contentPadding: const EdgeInsets.symmetric(
                    horizontal: 18,
                    vertical: 4,
                  ),
                  leading: Icon(
                    Icons.location_on_outlined,
                    color: weather.locationAlways
                        ? WatchTheme.statusGreen
                        : (weather.locationWhenInUse
                            ? WatchTheme.accentAmber
                            : WatchTheme.alertRed),
                  ),
                  title: const Text('Location Access'),
                  subtitle: Text(
                    weather.locationPermissionLabel,
                    style: TextStyle(
                      color: weather.locationAlways
                          ? WatchTheme.statusGreen
                          : (weather.locationWhenInUse
                              ? WatchTheme.accentAmber
                              : WatchTheme.alertRed),
                      fontWeight: FontWeight.w500,
                    ),
                  ),
                  trailing: weather.locationAlways
                      ? const Icon(
                          Icons.check_circle_outline,
                          color: WatchTheme.statusGreen,
                        )
                      : OutlinedButton(
                          onPressed: weather.requestAlwaysLocationPermission,
                          child: Text(
                            weather.locationWhenInUse ? 'Set Always' : 'Allow',
                          ),
                        ),
                ),
              ),
              const SettingsSectionHeader('API Keys'),
              SettingsGroupCard(
                child: Column(
                  children: [
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: const Icon(
                        Icons.vpn_key_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('PirateWeather API Key'),
                      subtitle: Text(
                        weather.maskedPirateWeatherKey,
                        style: WatchTheme.monoMicro(
                          fontSize: 13.5,
                          color: weather.hasPirateWeatherKey
                              ? WatchTheme.textMuted
                              : WatchTheme.textDim,
                          monospace: true,
                        ),
                      ),
                      trailing: OutlinedButton(
                        onPressed: () => _showApiKeyDialog(
                          title: 'PirateWeather API Key',
                          hint: 'Paste PirateWeather key',
                          hasExisting: weather.hasPirateWeatherKey,
                          onSave: weather.setPirateWeatherKey,
                        ),
                        child: Text(
                          weather.hasPirateWeatherKey ? 'Edit' : 'Paste',
                        ),
                      ),
                    ),
                    const Divider(indent: 18, endIndent: 18),
                    ListTile(
                      contentPadding: const EdgeInsets.symmetric(
                        horizontal: 18,
                        vertical: 4,
                      ),
                      leading: const Icon(
                        Icons.radar_outlined,
                        color: WatchTheme.textMuted,
                      ),
                      title: const Text('Rainbow.ai API Key'),
                      subtitle: Text(
                        weather.maskedRainbowAiKey,
                        style: WatchTheme.monoMicro(
                          fontSize: 13.5,
                          color: weather.hasRainbowAiKey
                              ? WatchTheme.textMuted
                              : WatchTheme.textDim,
                          monospace: true,
                        ),
                      ),
                      trailing: OutlinedButton(
                        onPressed: () => _showApiKeyDialog(
                          title: 'Rainbow.ai API Key',
                          hint: 'Paste Rainbow.ai token',
                          hasExisting: weather.hasRainbowAiKey,
                          onSave: weather.setRainbowAiKey,
                        ),
                        child: Text(
                          weather.hasRainbowAiKey ? 'Edit' : 'Paste',
                        ),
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

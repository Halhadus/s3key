// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:io';

import 'package:dbus/dbus.dart';
import 'package:tray_manager/tray_manager.dart';
import 'package:window_manager/window_manager.dart';

import 'settings.dart';

class DesktopController with WindowListener {
  TrayIcon? trayIcon;
  Menu? trayMenu;
  final trayItems = <MenuItem>[];
  final ClientSettings settings;
  final Future<void> Function() lock, quit;
  final void Function(String) report;
  DBusClient? bus, system;
  final subscriptions = <StreamSubscription<dynamic>>[];
  bool available = false,
      exiting = false,
      windowReady = false,
      rebinding = false,
      rebindRequested = false;
  Future<void>? closing, starting;
  Future<void> windowQueue = Future.value();
  int visibilityRequest = 0;
  StreamSubscription<dynamic>? sessionSubscription, sessionProperties;
  DBusObjectPath? boundSession;
  DesktopController(
    this.settings, {
    required this.lock,
    required this.quit,
    required this.report,
  });
  Future<void> start() => starting ??= initialize();
  Future<void> initialize() async {
    if (!Platform.isLinux || exiting) return;
    try {
      await windowManager.ensureInitialized();
      windowReady = true;
      windowManager.addListener(this);
      await windowManager.setPreventClose(true);
    } catch (error) {
      report('Window initialization: $error');
    }
    try {
      final icon = trayIcon =
          TrayIcon.create() ?? (throw StateError('Could not create tray icon'));
      final menu = trayMenu =
          Menu.create() ?? (throw StateError('Could not create tray menu'));
      icon.icon = ImageAsset.fromAsset('assets/tray.png');
      icon.setTooltip('S3Key');
      addTrayItem(menu, 'Open S3Key', show);
      addTrayItem(menu, 'Lock vault', lock);
      menu.addSeparator();
      addTrayItem(menu, 'Quit', quit);
      icon.setContextMenu(menu);
      icon.setContextMenuTrigger(ContextMenuTrigger.rightClicked);
      icon.setVisible(true);
    } catch (error) {
      report('Tray initialization: $error');
      trayIcon?.dispose();
      trayIcon = null;
    }
    try {
      bus = DBusClient.session();
      await updateHost();
      if (exiting) return;
      subscriptions.add(
        DBusSignalStream(
          bus!,
          interface: 'org.freedesktop.DBus',
          name: 'NameOwnerChanged',
        ).listen((signal) {
          if (signal.values.first.asString() == 'org.kde.StatusNotifierWatcher')
            updateHost();
        }, onError: (Object error) => report(error.toString())),
      );
      subscriptions.add(
        DBusSignalStream(
          bus!,
          interface: 'org.freedesktop.DBus.Properties',
          name: 'PropertiesChanged',
          path: DBusObjectPath('/StatusNotifierWatcher'),
        ).listen(
          (signal) => updateHost(),
          onError: (Object error) => report(error.toString()),
        ),
      );
      for (final interface in [
        'org.freedesktop.ScreenSaver',
        'org.gnome.ScreenSaver',
      ]) {
        subscriptions.add(
          DBusSignalStream(
            bus!,
            interface: interface,
            name: 'ActiveChanged',
          ).listen((signal) {
            if (signal.values.first.asBoolean()) lock();
          }, onError: (Object error) => report(error.toString())),
        );
      }
    } catch (error) {
      report('Session bus initialization: $error');
    }
    if (exiting) return;
    try {
      system = DBusClient.system();
      subscriptions.add(
        DBusSignalStream(
          system!,
          sender: 'org.freedesktop.login1',
          interface: 'org.freedesktop.login1.Manager',
          name: 'PrepareForSleep',
        ).listen((signal) {
          if (signal.values.first.asBoolean()) lock();
        }, onError: (Object error) => report(error.toString())),
      );
      for (final name in ['SessionNew', 'SessionRemoved']) {
        subscriptions.add(
          DBusSignalStream(
            system!,
            sender: 'org.freedesktop.login1',
            interface: 'org.freedesktop.login1.Manager',
            name: name,
          ).listen(
            (signal) => rebindSession(),
            onError: (Object error) => report(error.toString()),
          ),
        );
      }
      subscriptions.add(
        DBusSignalStream(
          system!,
          sender: 'org.freedesktop.login1',
          interface: 'org.freedesktop.DBus.Properties',
          name: 'PropertiesChanged',
        ).listen((signal) {
          if (signal.values.firstOrNull?.asString() ==
              'org.freedesktop.login1.User')
            rebindSession();
        }, onError: (Object error) => report(error.toString())),
      );
      await rebindSession();
    } catch (error) {
      report('System bus initialization: $error');
    }
  }

  Future<void> rebindSession() async {
    if (exiting || system == null) return;
    if (rebinding) {
      rebindRequested = true;
      return;
    }
    rebinding = true;
    try {
      do {
        rebindRequested = false;
        final path = await sessionPath();
        if (exiting) return;
        if (path == boundSession) continue;
        await sessionSubscription?.cancel();
        await sessionProperties?.cancel();
        sessionSubscription = sessionProperties = null;
        boundSession = null;
        if (exiting) return;
        if (path != null) {
          sessionSubscription =
              DBusSignalStream(
                system!,
                sender: 'org.freedesktop.login1',
                interface: 'org.freedesktop.login1.Session',
                name: 'Lock',
                path: path,
              ).listen(
                (signal) => lock(),
                onError: (Object error) => report(error.toString()),
              );
          boundSession = path;
          final remote = DBusRemoteObject(
            system!,
            name: 'org.freedesktop.login1',
            path: path,
          );
          Future<void> checkLocked() async {
            try {
              if ((await remote
                          .getProperty(
                            'org.freedesktop.login1.Session',
                            'LockedHint',
                            signature: DBusSignature('b'),
                          )
                          .timeout(const Duration(seconds: 3)))
                      .asBoolean() &&
                  !exiting &&
                  boundSession == path)
                await lock();
            } catch (error) {
              if (!exiting) report('Logind lock state: $error');
            }
          }

          sessionProperties =
              DBusSignalStream(
                system!,
                sender: 'org.freedesktop.login1',
                interface: 'org.freedesktop.DBus.Properties',
                name: 'PropertiesChanged',
                path: path,
              ).listen((signal) {
                if (signal.values.firstOrNull?.asString() ==
                    'org.freedesktop.login1.Session')
                  checkLocked();
              }, onError: (Object error) => report(error.toString()));
          await checkLocked();
        }
      } while (rebindRequested && !exiting);
    } catch (error) {
      report('Logind session detection: $error');
    } finally {
      rebinding = false;
    }
  }

  Future<DBusObjectPath?> sessionPath() async {
    final manager = DBusRemoteObject(
      system!,
      name: 'org.freedesktop.login1',
      path: DBusObjectPath('/org/freedesktop/login1'),
    );
    final errors = <String>[];
    Future<DBusObjectPath?> lookup(String method, DBusValue argument) async {
      try {
        final response = await manager
            .callMethod('org.freedesktop.login1.Manager', method, [
              argument,
            ], replySignature: DBusSignature('o'))
            .timeout(const Duration(seconds: 3));
        return response.returnValues.single.asObjectPath();
      } on DBusMethodResponseException catch (error) {
        errors.add('$method: $error');
        return null;
      } on TimeoutException catch (error) {
        errors.add('$method: $error');
        return null;
      }
    }

    final byPID = await lookup('GetSessionByPID', DBusUint32(pid));
    if (byPID != null) return byPID;
    final sessionID = Platform.environment['XDG_SESSION_ID'];
    if (sessionID != null && sessionID.isNotEmpty) {
      final byID = await lookup('GetSession', DBusString(sessionID));
      if (byID != null) return byID;
    }
    final userPath = await lookup('GetUserByPID', DBusUint32(pid));
    if (userPath != null) {
      try {
        final user = DBusRemoteObject(
              system!,
              name: 'org.freedesktop.login1',
              path: userPath,
            ),
            display =
                (await user
                        .getProperty(
                          'org.freedesktop.login1.User',
                          'Display',
                          signature: DBusSignature('(so)'),
                        )
                        .timeout(const Duration(seconds: 3)))
                    .asStruct();
        if (display.first.asString().isNotEmpty &&
            display.last.asObjectPath() != DBusObjectPath('/'))
          return display.last.asObjectPath();
        errors.add('Display: no graphical session');
      } on DBusMethodResponseException catch (error) {
        errors.add('Display: $error');
      }
    }
    report(
      'Could not resolve logind session; ScreenSaver and suspend listeners remain active. ${errors.join('; ')}',
    );
    return null;
  }

  Future<void> updateHost({bool activate = true}) async {
    if (bus == null || trayIcon == null) {
      available = false;
      return;
    }
    try {
      final watcher = DBusRemoteObject(
        bus!,
        name: 'org.kde.StatusNotifierWatcher',
        path: DBusObjectPath('/StatusNotifierWatcher'),
      );
      available =
          (await watcher
                  .getProperty(
                    'org.kde.StatusNotifierWatcher',
                    'IsStatusNotifierHostRegistered',
                  )
                  .timeout(const Duration(seconds: 3)))
              .asBoolean();
    } catch (error) {
      available = false;
      report('Tray host detection: $error');
    }
    if (activate && !available && !exiting && windowReady) {
      try {
        await show();
      } catch (error) {
        report('Window activation: $error');
      }
    }
  }

  Future<void> windowOperation(Future<void> Function() action) {
    final result = windowQueue.then((_) => action());
    windowQueue = result.then<void>(
      (_) {},
      onError: (Object error, StackTrace stack) {},
    );
    return result;
  }

  Future<void> show() {
    final request = ++visibilityRequest;
    return windowOperation(() async {
      if (exiting || !windowReady) throw StateError('Window is not ready');
      if (request != visibilityRequest)
        throw StateError('Window activation superseded');
      if (await windowManager.isMinimized()) await windowManager.restore();
      await windowManager.show();
      await windowManager.focus();
    });
  }

  @override
  void onWindowClose() async {
    if (exiting) return;
    final request = ++visibilityRequest;
    try {
      await updateHost(activate: false);
      if (exiting || request != visibilityRequest) return;
      if (settings.closeToTray && available) {
        if (settings.lockOnHide) await lock();
        await windowOperation(() async {
          if (!exiting && request == visibilityRequest)
            await windowManager.hide();
        });
      } else {
        await quit();
      }
    } catch (error) {
      report('Window close: $error');
    }
  }

  @override
  void onWindowMinimize() {
    if (settings.lockOnHide)
      unawaited(
        lock().catchError((Object error) {
          report(error.toString());
        }),
      );
  }

  void addTrayItem(Menu menu, String label, Future<void> Function() action) {
    final item =
        MenuItem.createWithLabelAndType(label, MenuItemType.normal) ??
        (throw StateError('Could not create tray menu item'));
    trayItems.add(item);
    item.addListener((event) {
      if (event is MenuItemClickedEvent)
        unawaited(
          action().catchError((Object error) {
            report(error.toString());
          }),
        );
    });
    menu.addItem(item);
  }

  Future<void> close({bool destroyWindow = true}) =>
      closing ??= finish(destroyWindow);
  Future<void> finish(bool destroyWindow) async {
    exiting = true;
    Future<void> cleanup(FutureOr<void> Function() action) async {
      try {
        await action();
      } catch (error) {
        report('Desktop cleanup: $error');
      }
    }

    await cleanup(() async {
      await starting;
    });
    await cleanup(() async {
      await windowQueue;
    });
    await cleanup(() async {
      await sessionSubscription?.cancel();
    });
    await cleanup(() async {
      await sessionProperties?.cancel();
    });
    for (final subscription in subscriptions) {
      await cleanup(subscription.cancel);
    }
    subscriptions.clear();
    await cleanup(() async {
      await bus?.close();
    });
    await cleanup(() async {
      await system?.close();
    });
    await cleanup(() {
      windowManager.removeListener(this);
    });
    await cleanup(() {
      trayIcon?.dispose();
    });
    trayIcon = null;
    await cleanup(() {
      trayMenu?.dispose();
    });
    trayMenu = null;
    for (final item in trayItems) {
      await cleanup(item.dispose);
    }
    trayItems.clear();
    if (destroyWindow) {
      if (windowReady)
        await windowManager.destroy();
      else
        exit(0);
    }
  }
}

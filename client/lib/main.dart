// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:file_selector/file_selector.dart';
import 'package:material_ui/material_ui.dart';
import 'package:flutter/services.dart';

import 'backend.dart';
import 'core/private_socket.dart';
import 'core/status.dart';
import 'ui/widgets.dart';
import 'ui/vault_editor.dart';
import 'ui/otp_fields.dart';
import 'core/uri_match.dart';
import 'core/desktop.dart';
import 'core/bytes.dart' show uuid;

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  if (Platform.isLinux && !acquireInstance()) {
    for (var i = 0; i < 20; i++) {
      if (await activateExisting()) break;
      await Future<void>.delayed(const Duration(milliseconds: 250));
    }
    exit(0);
  }
  runApp(const S3KeyApp());
}

Future<bool> activateExisting() async {
  Socket? socket;
  try {
    socket = await Socket.connect(
      InternetAddress(socketPath(), type: InternetAddressType.unix),
      0,
      timeout: const Duration(milliseconds: 500),
    );
    socket.writeln(jsonEncode({'action': 'open'}));
    await socket.flush();
    final reply = await socket
        .map<List<int>>((data) => data)
        .transform(utf8.decoder)
        .transform(const LineSplitter())
        .first
        .timeout(const Duration(seconds: 2));
    return (jsonDecode(reply) as Map)['opened'] == true;
  } on SocketException {
    return false;
  } on TimeoutException {
    return false;
  } on FormatException {
    return false;
  } finally {
    socket?.destroy();
  }
}

class S3KeyApp extends StatelessWidget {
  const S3KeyApp({super.key});
  @override
  Widget build(BuildContext context) => MaterialApp(
    title: 'S3Key',
    debugShowCheckedModeBanner: false,
    theme: ThemeData(
      colorSchemeSeed: const Color(0xff226a65),
      useMaterial3: true,
    ),
    darkTheme: ThemeData(
      colorSchemeSeed: const Color(0xff7ccdc0),
      brightness: Brightness.dark,
      useMaterial3: true,
    ),
    home: const ManagerScreen(),
  );
}

class ManagerScreen extends StatefulWidget {
  final Backend? backend;
  const ManagerScreen({super.key, this.backend});
  @override
  State<ManagerScreen> createState() => ManagerState();
}

class ManagerState extends State<ManagerScreen> with WidgetsBindingObserver {
  late final Backend backend;
  final search = TextEditingController(),
      fidoPin = TextEditingController(),
      oathPassword = TextEditingController();
  Map<String, dynamic> catalog = {}, vault = {'unlocked': false};
  final collections = <String, List>{};
  final outputs = <String, dynamic>{},
      applications = <String, Map<String, dynamic>>{},
      applicationErrors = <String, String>{};
  Map<String, dynamic> health = {}, fido = {};
  List<dynamic> devices = [], readers = [];
  Widget? prompt;
  VoidCallback? cancelPrompt;
  String? selectedDevice;
  String managementTab = 'Accounts';
  bool polling = false, requestingCode = false;
  int secretGeneration = 0;
  DesktopController? desktop;
  bool quitting = false;
  dynamic get output => outputs[section];
  set output(dynamic value) {
    outputs[section] = value;
  }

  String section = 'Overview', error = '', folder = '';
  bool busy = false,
      ready = false,
      prompting = false,
      disposing = false,
      initialized = false,
      initializing = false;
  Object? promptOwner;
  Timer? timer;
  AssetBundle? assets;
  List<Map<String, dynamic>> get entries => (vault['entries'] as List? ?? [])
      .map((v) => Map<String, dynamic>.from(v as Map))
      .toList();
  @override
  void initState() {
    super.initState();
    backend = widget.backend ?? Backend();
    for (final controller in [search, fidoPin, oathPassword]) {
      controller.addListener(backend.activity);
    }
    for (final controller in [fidoPin, oathPassword]) {
      controller.addListener(() {
        if (mounted) setState(() {});
      });
    }
    WidgetsBinding.instance.addObserver(this);
    HardwareKeyboard.instance.addHandler(keyboardActivity);
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    if (assets == null) {
      assets = DefaultAssetBundle.of(context);
      initialize();
    }
  }

  Future<void> initialize() async {
    if (initializing || initialized || disposing) return;
    initializing = true;
    try {
      catalog = Map<String, dynamic>.from(
        jsonDecode(await assets!.loadString('assets/actions.json')) as Map,
      );
      await backend.start();
      if (!mounted || disposing) {
        await backend.close();
        return;
      }
      backend.onVaultLocked = vaultLocked;
      if (Platform.isLinux && widget.backend == null) {
        desktop = DesktopController(
          backend.settings,
          lock: lockVault,
          quit: quit,
          report: (text) {
            if (mounted && !disposing)
              setState(() => error = text);
            else
              stderr.writeln(text);
          },
        );
        try {
          await desktop!.start();
        } catch (e) {
          if (mounted) setState(() => error = errorMessage(e));
        }
        if (!disposing && mounted) attachBrowserWindow();
      }
      if (!mounted || disposing) return;
      initialized = true;
      setState(() => ready = true);
      await discover();
      if (!mounted || disposing) return;
      timer?.cancel();
      timer = Timer.periodic(const Duration(seconds: 1), (_) => poll());
    } catch (e) {
      if (mounted)
        setState(() {
          ready = true;
          error = errorMessage(e);
        });
    } finally {
      initializing = false;
    }
  }

  @override
  void dispose() {
    disposing = true;
    WidgetsBinding.instance.removeObserver(this);
    HardwareKeyboard.instance.removeHandler(keyboardActivity);
    timer?.cancel();
    cancelPrompt?.call();
    backend.onVaultLocked = null;
    unawaited(
      backend.close().catchError((Object error) {
        stderr.writeln('Backend cleanup: $error');
      }),
    );
    unawaited(
      desktop?.close(destroyWindow: false).catchError((Object error) {
        stderr.writeln('Desktop cleanup: $error');
      }),
    );
    search.dispose();
    fidoPin.dispose();
    oathPassword.dispose();
    super.dispose();
  }

  bool keyboardActivity(KeyEvent event) {
    backend.activity();
    return false;
  }

  void vaultLocked() {
    if (!mounted || disposing) return;
    cancelPrompt?.call();
    fidoPin.clear();
    oathPassword.clear();
    setState(() {
      secretGeneration++;
      vault = {...vault, 'unlocked': false}..remove('entries');
      outputs.clear();
      codes.clear();
    });
  }

  Future<void> lockVault() async {
    backend.manager.vault.lock();
    try {
      await backend.clipboard.clear();
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    }
  }

  Future<void> quit() async {
    if (quitting) return;
    quitting = true;
    await lockVault();
    try {
      await backend.close();
    } finally {
      await desktop?.close();
    }
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.paused ||
        state == AppLifecycleState.detached) {
      lockVault();
    }
  }

  void notice(Object message) {
    if (mounted)
      ScaffoldMessenger.of(context)
          .showSnackBar(SnackBar(content: Text(message.toString())));
  }

  Future<dynamic> run(
    String method, [
    Map<String, dynamic> params = const {},
  ]) async {
    if (busy) return null;
    final epoch = backend.manager.vault.lockEpoch;
    setState(() {
      busy = true;
      error = '';
      if (['fido.delete', 'fido.reset'].contains(method))
        collections.remove('Passkeys');
      if (method == 'vault.import') {
        collections.remove('One-time passwords');
        codes.clear();
      }
    });
    try {
      final location = method == 'ssh.create_sk'
          ? await chooseExportLocation('id_s3key_sk')
          : null;
      if (method == 'ssh.create_sk' && location == null) return null;
      final operationEpoch = backend.manager.vault.lockEpoch,
          result = await backend.call(method, params);
      if (!mounted) return null;
      if ([
            'vault.unlock',
            'vault.reveal',
            'vault.export',
            'vault.save',
            'vault.import',
            'vault.password',
            'oath.calculate',
          ].contains(method) &&
          !identical(epoch, backend.manager.vault.lockEpoch))
        return null;
      if (result is Map && result['warning'] != null) notice(result['warning']);
      if (result is List && ['fido.list', 'oath.list'].contains(method)) {
        setState(
          () =>
              collections[method == 'fido.list'
                      ? 'Passkeys'
                      : 'One-time passwords'] =
                  result,
        );
      } else if (!method.startsWith('vault.') &&
          method != 'health' &&
          identical(operationEpoch, backend.manager.vault.lockEpoch)) {
        setState(
          () => output = result is Map
              ? (Map<String, dynamic>.from(result)..remove('download'))
              : result,
        );
      }
      if (result is Map && result['download'] is Map) {
        if (!identical(operationEpoch, backend.manager.vault.lockEpoch)) {
          if (method == 'ssh.create_sk')
            throw StateError(
              'SSH credential created but export interrupted by lock; a resident credential may remain.',
            );
          return null;
        }
        try {
          if (!await save(
            Map<String, dynamic>.from(result['download'] as Map),
            location: location,
          ))
            return null;
        } catch (error) {
          if (method == 'ssh.create_sk')
            throw StateError(
              'SSH credential was created, but saving the key failed: $error. A resident credential may remain on the device.',
            );
          rethrow;
        }
      }
      if ([
            'oath.rename',
            'oath.delete',
            'oath.reset',
            'fido.delete',
            'fido.reset',
          ].contains(method) &&
          vault['unlocked'] == true)
        setState(() => vault = {...vault, ...backend.manager.vault.summary()});
      return result;
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
      return null;
    } finally {
      if (mounted) setState(() => busy = false);
    }
  }

  void attachBrowserWindow() {
    backend.bridge?.onRequest = desktop!.show;
    backend.bridge?.onOpenVault = () async {
      await desktop!.show();
      if (!mounted || disposing) throw StateError('Window is not ready');
      if (!backend.manager.vault.unlocked) {
        if (busy || prompt != null)
          throw StateError('Finish the current operation, then open the vault');
        setState(() => section = 'Vault');
      }
    };
    backend.bridge?.onEditLogin = (target, slot, id, imported) async {
      final ticket = backend.manager.vault.identity;
      backend.manager.vault.require();
      await desktop!.show();
      if (!mounted ||
          disposing ||
          busy ||
          prompt != null ||
          prompting ||
          !backend.manager.vault.unlocked ||
          !identical(ticket, backend.manager.vault.identity))
        throw StateError('Finish the current operation and unlock your vault');
      final row = slot == null ? null : backend.manager.vault.entries[slot];
      if (slot != null &&
          (row == null || row['id'] != id || row['type'] != 'login'))
        throw StateError('Login changed; refresh the list');
      setState(() {
        section = 'Vault';
        folder = '';
        search.clear();
        vault = {...vault, ...backend.manager.vault.summary()};
      });
      unawaited(
        edit(
          row == null ? null : {'slot': slot, ...row},
          false,
          false,
          imported,
          row == null ? target : null,
        ),
      );
    };
  }

  Future<void> discover() async {
    if (!initialized) {
      await initialize();
      return;
    }
    if (Platform.isLinux && widget.backend == null && backend.bridge == null) {
      await backend.ensureBridge();
      if (!mounted || disposing) return;
      attachBrowserWindow();
    }
    final found = await run('devices');
    if (found is! List || !mounted) return;
    setState(() => devices = found);
    if (selectedDevice != null &&
        !devices.any(
          (d) =>
              d['path'] == selectedDevice &&
              (backend.io.generation == null ||
                  d['generation'] == backend.io.generation),
        ))
      disconnected();
    if (selectedDevice == null && devices.length == 1) {
      await connectDevice(devices.single['path'] as String);
    } else if (selectedDevice != null) {
      await refreshOverview();
    }
  }

  void disconnected() {
    cancelPrompt?.call();
    backend.manager.vault.lock();
    backend.io.path = backend.io.reader = backend.io.generation = null;
    fidoPin.clear();
    oathPassword.clear();
    setState(() {
      selectedDevice = null;
      folder = '';
      search.clear();
      health = {};
      fido = {};
      applications.clear();
      applicationErrors.clear();
      collections.clear();
      codes.clear();
      outputs.clear();
      vault = {'unlocked': false};
      readers = [];
    });
  }

  Future<void> connectDevice(String path) async {
    cancelPrompt?.call();
    fidoPin.clear();
    oathPassword.clear();
    setState(() {
      selectedDevice = path;
      folder = '';
      search.clear();
      outputs.clear();
      collections.clear();
      codes.clear();
      applications.clear();
      applicationErrors.clear();
      vault = {'unlocked': false};
      health = {};
      fido = {};
    });
    final result = await run('connect', {'path': path});
    if (!mounted) return;
    if (result is! Map) {
      disconnected();
      return;
    }
    setState(() {
      health = Map<String, dynamic>.from(result['health'] as Map);
      fido = Map<String, dynamic>.from(result['fido'] as Map);
    });
    try {
      final found = Platform.isAndroid
          ? <dynamic>[]
          : await backend.call('readers') as List;
      if (!mounted) return;
      setState(() => readers = found);
      final matching = readers
          .where((r) => r.toString().toLowerCase().contains('s3key'))
          .toList();
      if (matching.length == 1 && devices.length == 1)
        backend.io.reader = matching.single as String;
    } catch (e) {
      if (mounted)
        setState(() => applicationErrors['Smart card'] = errorMessage(e));
    }
    if (health.isNotEmpty) await refreshOverviewApplications();
  }

  Future<bool> refreshDevice() async {
    final result = await run('health');
    if (result is! Map || !mounted) return false;
    setState(() {
      health = Map<String, dynamic>.from(result['health'] as Map);
      fido = Map<String, dynamic>.from(result['fido'] as Map);
    });
    return true;
  }

  Future<void> refreshOverview() async {
    if (selectedDevice != null && !busy && await refreshDevice())
      await refreshOverviewApplications();
  }

  Future<void> refreshOverviewApplications() async {
    if (selectedDevice == null || busy || !mounted) return;
    final path = selectedDevice, generation = backend.io.generation;
    bool current() =>
        mounted &&
        !disposing &&
        selectedDevice == path &&
        backend.io.generation == generation;
    if (health['boot_status'] == 1) {
      setState(() => busy = true);
      try {
        for (
          var i = 0;
          i < 32 && current() && health['boot_status'] == 1;
          i++
        ) {
          await Future<void>.delayed(const Duration(milliseconds: 250));
          if (!current()) return;
          final result = await backend.call('health') as Map;
          if (!current()) return;
          setState(() {
            health = Map<String, dynamic>.from(result['health'] as Map);
            fido = Map<String, dynamic>.from(result['fido'] as Map);
          });
        }
      } catch (e) {
        if (current()) setState(() => error = errorMessage(e));
        return;
      } finally {
        if (mounted && !disposing) setState(() => busy = false);
      }
    }
    if (!current()) return;
    if (health['boot_status'] != 0 ||
        health['storage_ok'] != 1 ||
        health['crypto_fault'] != 0) {
      setState(
        () => error = health['boot_status'] == 1
            ? 'Firmware validation in progress; refresh when ready.'
            : 'Device applications unavailable (boot status ${health['boot_status']}).',
      );
      return;
    }
    await refresh();
    if (current()) await loadApplication('One-time passwords');
  }

  Future<void> refresh() async {
    if (selectedDevice == null) return;
    final epoch = backend.manager.vault.lockEpoch;
    if (mounted) setState(() => busy = true);
    try {
      final result = await backend.call('vault.info') as Map;
      if (mounted && identical(epoch, backend.manager.vault.lockEpoch))
        setState(() {
          vault = Map<String, dynamic>.from(result);
          applicationErrors.remove('Vault');
        });
    } catch (e) {
      if (mounted) setState(() => applicationErrors['Vault'] = errorMessage(e));
    } finally {
      if (mounted) setState(() => busy = false);
    }
  }

  Future<void> loadApplication(String name) async {
    if (selectedDevice == null || busy) return;
    final method = {
      'Passkeys': 'fido.info',
      'One-time passwords': 'oath.info',
      'OpenPGP': 'openpgp.info',
      'PIV': 'piv.info',
      'SSH': 'openpgp.info',
    }[name];
    if (method == null) return;
    setState(() => busy = true);
    try {
      final result = Map<String, dynamic>.from(
        await backend.call(method) as Map,
      );
      if (mounted)
        setState(() {
          applications[name] = result;
          applicationErrors.remove(name);
          if (name == 'Passkeys') fido = result;
        });
      if (name == 'Passkeys') {
        final archive = Map<String, dynamic>.from(
          await backend.call('fido.archive_info') as Map,
        );
        if (mounted) setState(() => applications['Archive'] = archive);
      }
      if (name == 'One-time passwords' && result['password_set'] == false) {
        final rows = await backend.call('oath.list') as List;
        if (mounted) setState(() => collections[name] = rows);
      }
    } catch (e) {
      if (mounted) setState(() => applicationErrors[name] = errorMessage(e));
    } finally {
      if (mounted) setState(() => busy = false);
    }
  }

  Future<void> poll() async {
    if (!mounted || busy || !ready || polling) return;
    polling = true;
    try {
      if (codes.isNotEmpty &&
          ['One-time passwords', 'Vault'].contains(section) &&
          mounted)
        setState(() {});
      if (selectedDevice != null) {
        final found = await backend.call('devices') as List;
        if (!mounted) return;
        if (!found.any(
          (d) =>
              d['path'] == selectedDevice &&
              (backend.io.generation == null ||
                  d['generation'] == backend.io.generation),
        )) {
          disconnected();
          return;
        }
        final state = Map<String, dynamic>.from(
          await backend.call('vault.status') as Map,
        );
        if (!mounted) return;
        if (vault['unlocked'] == true && state['unlocked'] != true)
          vaultLocked();
        if (vault['unlocked'] != state['unlocked'])
          setState(() {
            vault = {...vault, ...state};
            if (state['unlocked'] != true) vault.remove('entries');
          });
      }
      if (prompting || prompt != null) return;
      final requests = await backend.call('bridge.poll') as List;
      if (requests.isNotEmpty && mounted)
        await fill(Map<String, dynamic>.from(requests.first as Map));
      if (Platform.isAndroid) {
        final request = await Backend.channel.invokeMethod<Map>(
          'autofillRequest',
        );
        if (request != null && mounted)
          await fill(Map<String, dynamic>.from(request), android: true);
      }
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      polling = false;
    }
  }

  Future<String?> chooseExportLocation(String name) async {
    if (Platform.isAndroid)
      return Backend.channel.invokeMethod<String>('chooseSave', {'name': name});
    return (await getSaveLocation(suggestedName: name))?.path;
  }

  Future<bool> save(Map<String, dynamic> value, {String? location}) async {
    if (Platform.isAndroid) {
      if (location != null) {
        await Backend.channel.invokeMethod('saveChosen', {
          ...value,
          'uri': location,
        });
        return true;
      }
      return await Backend.channel.invokeMethod<bool>('save', value) ?? false;
    }
    final path =
        location ?? await chooseExportLocation(value['name'] as String);
    if (path == null) return false;
    final data = base64Decode(value['data'] as String);
    try {
      await writePrivateFile(path, data);
      return true;
    } finally {
      data.fillRange(0, data.length, 0);
    }
  }

  Future<bool> confirm(String title, String text) async {
    final result = await form(title, [
      input('confirmed', text, kind: 'bool', initial: false),
    ], button: 'Confirm');
    return result?['confirmed'] == true;
  }

  Map<String, dynamic> input(
    String key,
    String label, {
    String kind = 'text',
    dynamic initial = '',
    List<String>? choices,
  }) => {
    'key': key,
    'label': label,
    'kind': kind,
    'initial': initial,
    if (choices != null) 'choices': choices,
  };
  Future<String> generate(Map<String, dynamic> p) async =>
      (await backend.call('generate', p))['value'] as String;
  Future<Map<String, dynamic>?> form(
    String title,
    List<dynamic> fields, {
    String button = 'Save',
    SubmitAction? submit,
    Object? owner,
  }) async {
    if (prompt != null) return null;
    final result = Completer<Map<String, dynamic>?>();
    void finish(Map<String, dynamic>? value) {
      if (result.isCompleted) return;
      result.complete(value);
      if (mounted && !disposing)
        setState(() {
          prompt = null;
          cancelPrompt = null;
        });
    }

    setState(() {
      promptOwner = owner;
      cancelPrompt = () => finish(null);
      prompt = Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Align(
            alignment: Alignment.centerRight,
            child: TextButton.icon(
              onPressed: () => finish(null),
              icon: const Icon(Icons.close),
              label: const Text('Cancel'),
            ),
          ),
          InlineFields(
            title: title,
            fields: fields,
            generate: generate,
            button: button,
            submit: (values) async {
              if (values.containsKey('repeat') &&
                  values['password'] != values['repeat'])
                throw ArgumentError('Passwords do not match');
              if (submit != null && !await submit(values)) return false;
              finish(values);
              return true;
            },
          ),
        ],
      );
    });
    return result.future;
  }

  Future<String?> choose(
    String title,
    Map<String, String> choices, [
    String initial = '',
  ]) async {
    if (choices.isEmpty) return null;
    final result = await form(title, [
      {
        'key': 'choice',
        'label': title,
        'initial': choices.containsKey(initial) ? initial : choices.keys.first,
        'choices': choices.keys.toList(),
        'labels': choices,
      },
    ]);
    return result?['choice'] as String?;
  }

  Future<List<String>?> chooseMany(
    String title,
    Map<String, String> choices,
    Set<String> selected,
  ) async {
    final result = await form(title, [
      for (final e in choices.entries)
        input(e.key, e.value, kind: 'bool', initial: selected.contains(e.key)),
    ]);
    if (result == null) return null;
    return choices.keys.where((key) => result[key] == true).toList();
  }

  Future<void> unlock({bool create = false, Object? owner}) async {
    await form(
      create ? 'Create vault' : 'Unlock vault',
      [
        input('password', 'Master password', kind: 'secret'),
        if (create) input('repeat', 'Repeat master password', kind: 'secret'),
      ],
      button: create ? 'Create' : 'Unlock',
      owner: owner,
      submit: (p) async {
        final result = await run('vault.unlock', {...p, 'create': create});
        if (result is Map && mounted) {
          setState(
            () => vault = {...vault, ...Map<String, dynamic>.from(result)},
          );
          return true;
        }
        await refresh();
        return false;
      },
    );
  }

  Future<void> edit([
    Map<String, dynamic>? row,
    bool isFolder = false,
    bool oathOnly = false,
    Map<String, dynamic>? importedOtp,
    String? browserTarget,
  ]) async {
    if (prompt != null) return;
    final epoch = backend.manager.vault.lockEpoch;
    final data = <String, dynamic>{
      if (row != null)
        ...row
      else ...{
        'id': uuid(),
        'type': isFolder ? 'folder' : 'login',
        'folder': isFolder || browserTarget != null || folder == '@none'
            ? ''
            : folder,
        'uris': <Map<String, dynamic>>[],
        'passkeys': <String>[],
        'oath': '',
        if (browserTarget != null) ...browserLoginDefaults(browserTarget),
      },
    }..remove('slot');
    final done = Completer<void>();
    void finish() {
      if (done.isCompleted) return;
      importedOtp?.clear();
      done.complete();
      if (mounted && !disposing)
        setState(() {
          prompt = null;
          cancelPrompt = null;
        });
    }

    setState(() {
      cancelPrompt = finish;
      prompt = VaultEditor(
        entry: data,
        existing: row != null,
        oathOnly: oathOnly,
        importedOtp: importedOtp,
        loadOath: (password) async {
          if (!identical(epoch, backend.manager.vault.lockEpoch))
            throw StateError('Vault locked');
          final rows = await backend.call('vault.oath_list', {
            'password': password,
          }) as List;
          if (!mounted || !identical(epoch, backend.manager.vault.lockEpoch))
            throw StateError('Vault locked');
          return rows
              .map((item) => Map<String, dynamic>.from(item as Map))
              .toList();
        },
        createOath: (params) async {
          if (!identical(epoch, backend.manager.vault.lockEpoch))
            throw StateError('Vault locked');
          try {
            final created = Map<String, dynamic>.from(
              await backend.call('vault.oath_create', params) as Map,
            );
            if (!mounted || !identical(epoch, backend.manager.vault.lockEpoch))
              throw StateError(
                'TOTP account created, but the vault was locked before linking',
              );
            return created;
          } finally {
            collections.remove('One-time passwords');
            codes.clear();
          }
        },
        folders: entries.where((e) => e['type'] == 'folder').toList(),
        cancel: finish,
        reveal: () async => Map<String, dynamic>.from(
          await backend.call('vault.reveal', {
            'slot': row!['slot'],
            'entry_id': row['id'],
          }) as Map,
        ),
        generate: () => generate(backend.settings.generator.toJson()),
        createFolder: (name) async {
          final id = uuid(),
              result = await backend.call('vault.save', {
                'entry': {'id': id, 'type': 'folder', 'name': name},
              });
          if (!mounted || !identical(epoch, backend.manager.vault.lockEpoch))
            throw StateError('Vault locked during the operation');
          setState(
            () =>
                vault = {...vault, ...Map<String, dynamic>.from(result as Map)},
          );
          return id;
        },
        save: (changes) async {
          final result = await backend.call('vault.save', {
            'entry': changes,
            if (row != null) 'slot': row['slot'],
          });
          if (!mounted ||
              backend.manager.vault.unlocked == false ||
              !identical(epoch, backend.manager.vault.lockEpoch))
            return false;
          setState(
            () =>
                vault = {...vault, ...Map<String, dynamic>.from(result as Map)},
          );
          finish();
          return true;
        },
      );
    });
    await done.future;
  }

  Future<void> link(Map<String, dynamic> row, bool passkey) async {
    if (!passkey) {
      await edit(row, false, true);
      return;
    }
    final epoch = backend.manager.vault.lockEpoch;
    if (options['clientPin'] != true) {
      setState(() => error = 'Set a FIDO PIN to manage passkey links.');
      return;
    }
    dynamic list;
    final entered = await form(
      'Access passkeys',
      [input('pin', 'FIDO PIN', kind: 'secret')],
      submit: (params) async {
        list = await run('fido.list', params);
        return list is List;
      },
    );
    if (entered == null ||
        list is! List ||
        !mounted ||
        !identical(epoch, backend.manager.vault.lockEpoch))
      return;
    final data = Map<String, dynamic>.from(row)..remove('slot'),
        refs = Set<String>.from(data['passkeys'] as List? ?? []),
        choices = {
          for (final item in list)
            item['reference'] as String:
                '${item['rp']['id']} · ${item['user']['name'] ?? ''}',
          for (final ref in refs.where(
            (ref) => !list.any((item) => item['reference'] == ref),
          ))
            ref: 'Unavailable passkey (${ref.substring(0, 12)}…)',
        };
    final selected = await chooseMany('Linked passkeys', choices, refs);
    if (selected == null) return;
    data['passkeys'] = selected;
    if (!identical(epoch, backend.manager.vault.lockEpoch)) return;
    final result = await run('vault.save', {
      'entry': data,
      'slot': row['slot'],
    });
    if (result is Map && mounted)
      setState(() => vault = {...vault, ...Map<String, dynamic>.from(result)});
  }

  Future<int?> pickLogin(
    String target,
    Set<int> matches, {
    Object? owner,
  }) async {
    if (prompt != null) return null;
    final result = Completer<int?>();
    void finish(int? slot) {
      if (result.isCompleted) return;
      result.complete(slot);
      if (mounted && !disposing)
        setState(() {
          prompt = null;
          cancelPrompt = null;
        });
    }

    setState(() {
      promptOwner = owner;
      cancelPrompt = () => finish(null);
      prompt = LoginPicker(
        entries: entries.where((e) => e['type'] == 'login').toList(),
        matching: matches,
        target: target,
        select: finish,
      );
    });
    return result.future;
  }

  Future<void> fill(
    Map<String, dynamic> request, {
    bool android = false,
  }) async {
    prompting = true;
    final fillOwner = Object();
    var answered = false, expired = false, finished = false;
    Map<String, dynamic>? revealed;
    var epoch = backend.manager.vault.lockEpoch;
    var checking = false;
    final timer = Timer.periodic(const Duration(milliseconds: 250), (_) async {
      if (finished || answered || expired || checking) return;
      checking = true;
      try {
        final active = android
            ? await Backend.channel.invokeMethod<bool>('autofillActive', {
                    'id': request['id'],
                  }) ==
                  true
            : backend.bridge?.hasRequest(request['id']) == true;
        if (!active && !answered && !finished) {
          expired = true;
          if (identical(promptOwner, fillOwner)) cancelPrompt?.call();
        }
      } catch (error) {
        if (finished) return;
        expired = true;
        if (identical(promptOwner, fillOwner)) cancelPrompt?.call();
        if (mounted) setState(() => this.error = errorMessage(error));
      } finally {
        checking = false;
      }
    });
    try {
      if (!android) {
        if (!backend.manager.vault.unlocked) return;
        if (mounted)
          setState(
            () => vault = {...vault, ...backend.manager.vault.summary()},
          );
      } else {
        if (vault['configured'] == null) await refresh();
        if (vault['unlocked'] != true)
          await unlock(create: vault['configured'] == false, owner: fillOwner);
      }
      if (vault['unlocked'] != true || expired) return;
      epoch = backend.manager.vault.lockEpoch;
      final target = targetUri((request['url'] ?? request['origin']) as String),
          matches = <int>{};
      for (final row in entries.where((row) => row['type'] == 'login')) {
        if (await matchesEntry(
          row,
          target,
          backend.settings.uriMode,
          backend.settings.equivalents,
        ))
          matches.add(row['slot'] as int);
      }
      if (expired || !identical(epoch, backend.manager.vault.lockEpoch)) return;
      var slot = request['slot'] as int?;
      if (slot != null &&
          !entries.any(
            (row) =>
                row['slot'] == slot &&
                row['type'] == 'login' &&
                (android || row['id'] == request['entry_id']),
          ))
        throw StateError('Login changed; refresh the list');
      if (slot == null)
        slot = await pickLogin(target, matches, owner: fillOwner);
      if (slot == null ||
          expired ||
          !identical(epoch, backend.manager.vault.lockEpoch))
        return;
      final mismatch = !matches.contains(slot),
          insecure = target.startsWith('http:'),
          row = entries.firstWhere((row) => row['slot'] == slot);
      if (mismatch || insecure) {
        final decision = await form(
          'Confirm autofill destination',
          [
            input(
              'confirmed',
              'Fill this login into $target${insecure ? ' over unencrypted HTTP' : ''}?',
              kind: 'bool',
              initial: false,
            ),
            if (mismatch && (row['uris'] as List? ?? []).length < 8)
              input(
                'remember',
                'Add this destination to the login',
                kind: 'bool',
                initial: false,
              ),
          ],
          button: 'Fill',
          owner: fillOwner,
        );
        if (decision?['confirmed'] != true ||
            expired ||
            !identical(epoch, backend.manager.vault.lockEpoch))
          return;
        if (decision?['remember'] == true) {
          final entry = Map<String, dynamic>.from(row)..remove('slot');
          entry['uris'] = [
            ...row['uris'] as List? ?? [],
            {'uri': target, 'match': 'exact'},
          ];
          final result = await backend.call('vault.save', {
            'entry': entry,
            'slot': slot,
          });
          if (!mounted ||
              expired ||
              !identical(epoch, backend.manager.vault.lockEpoch))
            return;
          setState(
            () =>
                vault = {...vault, ...Map<String, dynamic>.from(result as Map)},
          );
        }
      }
      var includeCode =
          request['code_only'] == true || backend.settings.includeTotp;
      var oathAccess = <String, dynamic>{'password': ''};
      if (includeCode && (row['oath'] as String? ?? '').isNotEmpty) {
        if (!applications.containsKey('One-time passwords'))
          await loadApplication('One-time passwords');
        final state = applications['One-time passwords'];
        if (state == null) {
          if (request['code_only'] == true)
            throw StateError('OATH status is unavailable');
          notice('Linked TOTP unavailable');
          includeCode = false;
        }
        if (state?['password_set'] == true) {
          final entered = await form('OATH access', [
            input('password', 'OATH password', kind: 'secret'),
          ], owner: fillOwner);
          if (entered == null) {
            if (request['code_only'] == true) return;
            includeCode = false;
          } else {
            oathAccess = entered;
          }
        }
      } else {
        includeCode = false;
      }
      if (expired || !identical(epoch, backend.manager.vault.lockEpoch)) return;
      if (android) {
        revealed = await backend.call('vault.reveal', {
          'slot': slot,
          'entry_id': row['id'],
        }) as Map<String, dynamic>;
        final answer = <String, dynamic>{
          'origin': request['origin'],
          'id': request['id'],
          'username': revealed['username'] ?? '',
          'password': revealed['password'] ?? '',
        };
        if (includeCode) {
          try {
            final name = utf8.decode(base64Decode(row['oath'] as String)),
                accounts = await backend.call('oath.list', oathAccess) as List;
            if (!accounts.any(
              (a) => a['reference'] == row['oath'] && a['type'] == 'totp',
            ))
              throw StateError('Linked TOTP is unavailable');
            final code = await backend.call('oath.calculate', {
              ...oathAccess,
              'name': name,
            }) as Map;
            if ((code['expires_at'] as num) >
                DateTime.now().millisecondsSinceEpoch) {
              answer['totp'] = code['code'];
              answer['expires_at'] = code['expires_at'];
            }
          } catch (error) {
            notice('Linked TOTP unavailable: $error');
          }
        }
        try {
          if (expired ||
              !backend.manager.vault.unlocked ||
              !identical(epoch, backend.manager.vault.lockEpoch))
            return;
          if (answer['expires_at'] is num &&
              (answer['expires_at'] as num) <=
                  DateTime.now().millisecondsSinceEpoch) {
            answer.remove('totp');
          }
          answer.remove('expires_at');
          if (await Backend.channel.invokeMethod<bool>(
                'autofillAnswer',
                answer,
              ) !=
              true)
            throw StateError('Autofill request expired');
        } finally {
          answer.clear();
        }
      } else {
        await backend.call('bridge.answer', {
          'id': request['id'],
          'allow': true,
          'slot': slot,
          'entry_id': row['id'],
          'override': mismatch,
          'http_confirmed': insecure,
          'totp': includeCode,
          'oath_password': oathAccess['password'],
        });
      }
      answered = true;
      oathAccess.clear();
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      finished = true;
      timer.cancel();
      revealed?.clear();
      try {
        if (!answered) {
          if (android) {
            await Backend.channel.invokeMethod('autofillAnswer', {
              'id': request['id'],
              'cancel': true,
            });
          } else {
            try {
              await backend.call('bridge.answer', {
                'id': request['id'],
                'allow': false,
              });
            } catch (e) {
              if (mounted) setState(() => error = errorMessage(e));
            }
          }
        }
      } catch (e) {
        if (mounted) setState(() => error = errorMessage(e));
      } finally {
        prompting = false;
        if (identical(promptOwner, fillOwner)) promptOwner = null;
      }
    }
  }

  Future<void> copyTotp(Map<String, dynamic> row) async {
    if (requestingCode) return;
    requestingCode = true;
    try {
      backend.manager.vault.require();
      final ticket = backend.manager.vault.identity;
      if (!applications.containsKey('One-time passwords'))
        await loadApplication('One-time passwords');
      if (applications['One-time passwords'] == null)
        throw StateError('OATH status is unavailable');
      final p = applications['One-time passwords']?['password_set'] == true
          ? await form('OATH access', [
              input('password', 'OATH password', kind: 'secret'),
            ])
          : <String, dynamic>{'password': ''};
      if (p == null) return;
      if (mounted) setState(() => busy = true);
      final accounts = await backend.call('oath.list', p) as List;
      if (!accounts.any(
        (entry) => entry['reference'] == row['oath'] && entry['type'] == 'totp',
      ))
        throw StateError('Linked TOTP is unavailable');
      final name = utf8.decode(base64Decode(row['oath'] as String)),
          value =
              await backend.call('oath.calculate', {...p, 'name': name}) as Map;
      backend.manager.vault.check(ticket);
      if (mounted)
        setState(() => codes[name] = Map<String, dynamic>.from(value));
      await copy(value['code'] as String);
      p.clear();
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      requestingCode = false;
      if (mounted) setState(() => busy = false);
    }
  }

  Future<void> copy(String value) async {
    backend.activity();
    try {
      await backend.clipboard.copy(
        value,
        Duration(seconds: backend.settings.clipboardSeconds),
      );
      notice('Copied');
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    }
  }

  Future<void> vaultAction(String value) async {
    if (value == 'lock') {
      await lockVault();
      if (!busy) await refresh();
      return;
    }
    if (value == 'password')
      await form('Change master password', [
        input('password', 'New master password', kind: 'secret'),
        input('repeat', 'Repeat master password', kind: 'secret'),
      ], submit: (p) async => await run('vault.password', p) != null);
    if (value == 'import' && Platform.isAndroid) {
      try {
        final device = selectedDevice,
            generation = backend.io.generation,
            file = await openFile();
        if (file == null ||
            !mounted ||
            device != selectedDevice ||
            generation != backend.io.generation)
          return;
        final data = await readBoundedFile(file, 1048576);
        try {
          if (!backend.manager.vault.unlocked) await unlock();
          if (!backend.manager.vault.unlocked ||
              !mounted ||
              device != selectedDevice ||
              generation != backend.io.generation)
            return;
          await form(
            'Import vault',
            [
              input('password', 'Backup password', kind: 'secret'),
              input('oath_password', 'OATH password (if set)', kind: 'secret'),
            ],
            submit: (p) async {
              if (await run('vault.import', {
                    ...p,
                    'data': base64Encode(data),
                  }) ==
                  null)
                return false;
              await refresh();
              return true;
            },
          );
        } finally {
          data.fillRange(0, data.length, 0);
        }
      } catch (e) {
        if (mounted) setState(() => error = errorMessage(e));
      }
      return;
    }
    if (value == 'import' || value == 'export')
      await form(
        value == 'import'
            ? 'Import vault and OATH'
            : 'Export vault and OATH (touch device button when requested)',
        [
          if (value == 'import') input('data', 'Vault backup', kind: 'file'),
          input('password', 'Backup password', kind: 'secret'),
          input('oath_password', 'OATH password (if set)', kind: 'secret'),
        ],
        submit: (p) async {
          if (await run('vault.$value', p) == null) return false;
          if (value == 'import') await refresh();
          return true;
        },
      );
    if (value == 'reset' &&
        await confirm(
          'Erase vault?',
          'Delete all logins and folders? Hold the device button for five seconds when requested.',
        )) {
      await run('vault.reset');
      await refresh();
    }
  }

  Widget message(String text, {bool failure = false}) => Container(
    width: double.infinity,
    margin: const EdgeInsets.only(bottom: 16),
    padding: const EdgeInsets.all(16),
    decoration: BoxDecoration(
      color: failure
          ? Theme.of(context).colorScheme.errorContainer
          : Theme.of(context).colorScheme.surfaceContainerHighest,
      borderRadius: BorderRadius.circular(12),
    ),
    child: Text(text),
  );
  String yes(dynamic value) => value == null
      ? 'Unavailable'
      : value == true || value == 1
      ? 'On'
      : 'Off';
  String bytes(dynamic value) =>
      value is num ? '${(value / 1024).toStringAsFixed(1)} KiB' : 'Unavailable';
  String security(String name) =>
      {
        'factory_default': 'Factory default',
        'changed': 'Changed',
        'not_set': 'Not set',
        'set': 'Set',
        'unknown': 'Unknown',
      }[(health['application_security'] as Map?)?[name]] ??
      'Unavailable';
  Map get options => fido['options'] as Map? ?? {};
  Widget get deviceRequired =>
      message('Connect an S3Key and select its USB device in Overview.');
  Widget overview() => ListView(
    children: [
      Panel(
        title: 'S3Key',
        trailing: OutlinedButton.icon(
          onPressed: busy ? null : discover,
          icon: const Icon(Icons.refresh),
          label: const Text('Refresh'),
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            if (devices.isEmpty)
              const Text('No S3Key connected')
            else
              Wrap(
                spacing: 16,
                runSpacing: 12,
                children: [
                  SizedBox(
                    width: MediaQuery.sizeOf(context).width < 420
                        ? MediaQuery.sizeOf(context).width - 88
                        : 300,
                    child: DropdownButtonFormField<String>(
                      key: ValueKey('device-$selectedDevice'),
                      initialValue: selectedDevice,
                      isExpanded: true,
                      decoration: const InputDecoration(
                        labelText: 'USB device',
                      ),
                      items: [
                        for (final d in devices)
                          DropdownMenuItem(
                            value: d['path'] as String,
                            child: Text('${d['name']} · ${d['path']}'),
                          ),
                      ],
                      onChanged: busy
                          ? null
                          : (path) {
                              if (path != null) connectDevice(path);
                            },
                    ),
                  ),
                  if (Platform.isLinux && readers.isNotEmpty)
                    SizedBox(
                      width: MediaQuery.sizeOf(context).width < 500
                          ? MediaQuery.sizeOf(context).width - 88
                          : 380,
                      child: DropdownButtonFormField<String>(
                        key: ValueKey('reader-${backend.io.reader}'),
                        initialValue: backend.io.reader,
                        isExpanded: true,
                        decoration: const InputDecoration(
                          labelText: 'Smart-card reader',
                        ),
                        items: [
                          for (final reader in readers)
                            DropdownMenuItem(
                              value: reader as String,
                              child: Text(
                                reader,
                                overflow: TextOverflow.ellipsis,
                              ),
                            ),
                        ],
                        onChanged: busy
                            ? null
                            : (reader) async {
                                await run('select_reader', {'reader': reader});
                                oathPassword.clear();
                                collections.clear();
                                codes.clear();
                                applications.clear();
                                applicationErrors.clear();
                                await refreshOverview();
                              },
                      ),
                    ),
                  if (Platform.isAndroid)
                    OutlinedButton(
                      onPressed: () =>
                          Backend.channel.invokeMethod('autofillSettings'),
                      child: const Text('Autofill settings'),
                    ),
                ],
              ),
            if (health.isNotEmpty)
              Padding(
                padding: const EdgeInsets.only(top: 16),
                child: Text(
                  health['boot_status'] == 1
                      ? 'Firmware validation in progress…'
                      : 'Connected · Firmware ${firmwareLabel(health['firmware'])}',
                ),
              ),
            for (final e in applicationErrors.entries)
              Padding(
                padding: const EdgeInsets.only(top: 12),
                child: Text(
                  '${e.key}: ${e.value}',
                  style: TextStyle(color: Theme.of(context).colorScheme.error),
                ),
              ),
          ],
        ),
      ),
      const SizedBox(height: 16),
      if (health.isNotEmpty) ...[
        PanelGrid(
          children: [
            Panel(
              title: 'Passkeys',
              child: Facts({
                'Stored':
                    '${health['resident_used']} / ${health['resident_slots']}',
                'Remaining slots':
                    (health['resident_slots'] as int) -
                    (health['resident_used'] as int),
                'FIDO PIN': options['clientPin'] == true ? 'Set' : 'Not set',
                'Always require verification': yes(options['alwaysUv']),
                'Minimum PIN length': fido['min_pin_length'],
                'PIN change required': yes(fido['force_pin_change']),
              }),
            ),
            Panel(
              title: 'Device security',
              child: Facts({
                'Secure Boot': yes(health['secure_boot']),
                'Flash Encryption': yes(health['flash_encryption']),
                'USB JTAG disabled': yes(health['usb_jtag_disabled']),
                'Pad JTAG disabled': yes(health['pad_jtag_disabled']),
                'Storage': health['storage_ok'] == 1 ? 'Ready' : 'Error',
                'Crypto self-test': health['crypto_fault'] == 0
                    ? 'Passed'
                    : 'Failed',
              }),
            ),
            Panel(
              title: 'Power and memory',
              child: Facts({
                'Temperature': health['temperature_valid'] == 1
                    ? '${health['temperature_c']} °C'
                    : 'Unavailable',
                'Peak temperature': health['temperature_valid'] == 1
                    ? '${health['peak_temperature_c']} °C'
                    : 'Unavailable',
                'CPU frequency': health['cpu_current_mhz'] == null
                    ? 'Unavailable'
                    : '${health['cpu_current_mhz']} MHz',
                'CPU range':
                    '${health['cpu_min_mhz']}–${health['cpu_max_mhz']} MHz',
                'Thermal throttling': yes(health['thermal_throttled']),
                'Free internal memory': bytes(health['free_internal_bytes']),
                'Free credential storage': bytes(health['storage_free_bytes']),
              }),
            ),
            Panel(
              title: 'Passwords and PINs',
              child: Facts({
                'OpenPGP user PIN': security('openpgp_user_pin'),
                'OpenPGP admin PIN': security('openpgp_admin_pin'),
                'PIV PIN': security('piv_pin'),
                'PIV PUK': security('piv_puk'),
                'PIV management key': security('piv_management_key'),
                'OATH password': security('oath_password'),
                'Vault master password': security('vault_password'),
              }),
            ),
            Panel(
              title: 'Password vault',
              child: Facts({
                'Master password': vault['configured'] == null
                    ? 'Unavailable'
                    : vault['configured'] == true
                    ? 'Set'
                    : 'Not set',
                'Access': vault['configured'] == false
                    ? 'Not configured'
                    : vault['unlocked'] == true
                    ? 'Unlocked'
                    : vault['configured'] == true
                    ? 'Locked'
                    : 'Unavailable',
                'Attempts remaining': vault['configured'] == true
                    ? vault['retries']
                    : '—',
                'Free vault storage': bytes(vault['free_bytes']),
                'Entry slots': vault['slots'],
              }),
            ),
          ],
        ),
        const SizedBox(height: 16),
      ],
    ],
  );
  Widget vaultView() {
    if (selectedDevice == null) return deviceRequired;
    if (applicationErrors['Vault'] != null)
      return Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          message(applicationErrors['Vault']!, failure: true),
          OutlinedButton(
            onPressed: busy ? null : refresh,
            child: const Text('Retry'),
          ),
        ],
      );
    if (vault['configured'] == null)
      return const Center(child: Text('Reading vault status…'));
    if (vault['unlocked'] != true) {
      final create = vault['configured'] == false;
      return ListView(
        children: [
          message(
            create
                ? 'No master password has been set. Create the vault to store logins.'
                : vault['retries'] == 0
                ? 'Vault authentication is blocked.'
                : 'Vault locked · ${vault['retries']} attempts remaining',
          ),
          if (vault['retries'] != 0)
            InlineFields(
              key: ValueKey('unlock-$create-$secretGeneration'),
              title: create ? 'Set master password' : 'Unlock vault',
              fields: [
                input('password', 'Master password', kind: 'secret'),
                if (create)
                  input('repeat', 'Repeat master password', kind: 'secret'),
              ],
              busy: busy,
              button: create ? 'Create vault' : 'Unlock',
              submit: (p) async {
                if (create && p['password'] != p['repeat'])
                  throw ArgumentError('Passwords do not match');
                final result = await run('vault.unlock', {
                  ...p,
                  'create': create,
                });
                if (result is Map && mounted) {
                  setState(
                    () => vault = {
                      ...vault,
                      ...Map<String, dynamic>.from(result),
                    },
                  );
                  return true;
                }
                await refresh();
                return false;
              },
            ),
          const SizedBox(height: 16),
          Align(
            alignment: Alignment.centerLeft,
            child: OutlinedButton(
              onPressed: busy ? null : () => vaultAction('reset'),
              child: const Text('Erase vault'),
            ),
          ),
        ],
      );
    }
    final rows = entries
        .where(
          (r) =>
              (folder.isEmpty ||
                  (folder == '@none'
                      ? r['type'] == 'login' &&
                            (r['folder'] as String? ?? '').isEmpty
                      : r['folder'] == folder)) &&
              '${r['name']} ${r['username']} ${entryUris(r)}'
                  .toLowerCase()
                  .contains(search.text.toLowerCase()),
        )
        .toList();
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Wrap(
          alignment: WrapAlignment.spaceBetween,
          spacing: 16,
          runSpacing: 12,
          crossAxisAlignment: WrapCrossAlignment.center,
          children: [
            Text(
              '${entries.length} / ${vault['slots']} entries · ${bytes(vault['free_bytes'])} free',
            ),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                FilledButton.icon(
                  onPressed: busy ? null : () => edit(),
                  icon: const Icon(Icons.add),
                  label: const Text('Login'),
                ),
                OutlinedButton.icon(
                  onPressed: busy ? null : () => edit(null, true),
                  icon: const Icon(Icons.create_new_folder_outlined),
                  label: const Text('Folder'),
                ),
                for (final item in {
                  'password': 'Master password',
                  'import': 'Import',
                  'export': 'Export',
                  'lock': 'Lock',
                }.entries)
                  OutlinedButton(
                    onPressed: busy && item.key != 'lock'
                        ? null
                        : () => vaultAction(item.key),
                    child: Text(item.value),
                  ),
              ],
            ),
          ],
        ),
        const SizedBox(height: 16),
        TextField(
          controller: search,
          onChanged: (_) => setState(() {}),
          decoration: const InputDecoration(
            prefixIcon: Icon(Icons.search),
            hintText: 'Search logins, usernames and URIs',
          ),
        ),
        const SizedBox(height: 12),
        SingleChildScrollView(
          scrollDirection: Axis.horizontal,
          child: Row(
            spacing: 8,
            children: [
              ChoiceChip(
                label: const Text('All entries'),
                selected: folder.isEmpty,
                onSelected: (_) => setState(() => folder = ''),
              ),
              ChoiceChip(
                label: const Text('No folder'),
                selected: folder == '@none',
                onSelected: (_) => setState(() => folder = '@none'),
              ),
              for (final item in entries.where((r) => r['type'] == 'folder'))
                ChoiceChip(
                  label: Text(item['name'] as String),
                  selected: folder == item['id'],
                  onSelected: (_) =>
                      setState(() => folder = item['id'] as String),
                ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        Expanded(
          child: rows.isEmpty
              ? const Center(child: Text('No matching entries'))
              : ListView.separated(
                  itemCount: rows.length,
                  separatorBuilder: (_, i) => const SizedBox(height: 10),
                  itemBuilder: (context, i) {
                    final row = rows[i], isFolder = row['type'] == 'folder';
                    return Panel(
                      title: row['name'] as String,
                      trailing: Icon(
                        isFolder ? Icons.folder_outlined : Icons.key_outlined,
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.stretch,
                        children: [
                          if (!isFolder)
                            Text(
                              [
                                row['username'],
                                entryUris(row),
                              ].where((s) => s != null && s != '').join(' · '),
                            ),
                          if (!isFolder)
                            Padding(
                              padding: const EdgeInsets.symmetric(vertical: 8),
                              child: Text(
                                '${(row['passkeys'] as List? ?? []).length} linked passkeys · ${(row['oath'] as String? ?? '').isEmpty ? 'No OATH link' : 'OATH linked'}',
                              ),
                            ),
                          Wrap(
                            spacing: 8,
                            runSpacing: 4,
                            children: [
                              TextButton(
                                onPressed: busy ? null : () => edit(row),
                                child: const Text('Edit'),
                              ),
                              if (!isFolder) ...[
                                for (final field in ['username', 'password'])
                                  TextButton(
                                    onPressed: busy
                                        ? null
                                        : () async {
                                            if (field == 'username') {
                                              await copy(
                                                row['username'] as String? ??
                                                    '',
                                              );
                                            } else {
                                              final value = await run(
                                                'vault.reveal',
                                                {
                                                  'slot': row['slot'],
                                                  'entry_id': row['id'],
                                                },
                                              );
                                              if (value is Map &&
                                                  backend
                                                      .manager
                                                      .vault
                                                      .unlocked) {
                                                await copy(
                                                  value[field] as String? ?? '',
                                                );
                                                value.clear();
                                              }
                                            }
                                          },
                                    child: Text('Copy $field'),
                                  ),
                                TextButton(
                                  onPressed: busy
                                      ? null
                                      : () => link(row, true),
                                  child: const Text('Passkey links'),
                                ),
                                TextButton(
                                  onPressed: busy
                                      ? null
                                      : () => link(row, false),
                                  child: const Text('OATH link'),
                                ),
                                if ((row['oath'] as String? ?? '').isNotEmpty)
                                  TextButton(
                                    onPressed: busy
                                        ? null
                                        : () => copyTotp(row),
                                    child: const Text('Copy TOTP'),
                                  ),
                              ],
                              TextButton(
                                onPressed: busy
                                    ? null
                                    : () async {
                                        if (await confirm(
                                          'Delete ${row['name']}?',
                                          'Delete this entry',
                                        )) {
                                          await run('vault.delete', {
                                            'slot': row['slot'],
                                            'entry_id': row['id'],
                                          });
                                          await refresh();
                                        }
                                      },
                                child: const Text('Delete'),
                              ),
                            ],
                          ),
                        ],
                      ),
                    );
                  },
                ),
        ),
      ],
    );
  }

  String actionGroup(dynamic action) {
    final method = action['method'] as String;
    if (method.contains('pin') ||
        method.contains('password') ||
        method.contains('retries') ||
        method.contains('reset') ||
        method.contains('always_uv') ||
        method.contains('exportable') ||
        method.contains('touch') ||
        method.contains('multiple_signatures') ||
        method.contains('management_key') ||
        method.contains('kdf') ||
        method.contains('unblock'))
      return 'Security';
    if (method.contains('holder') ||
        method.contains('private') ||
        method.contains('aes_key'))
      return 'Card';
    return 'Keys';
  }

  List<dynamic> actionFields(dynamic action) {
    final method = action['method'] as String;
    return [
      for (final original in action['fields'] as List)
        if (!(method == 'openpgp.reset' &&
                original['key'] == 'admin_pin' &&
                (applications['OpenPGP']?['terminated'] == true ||
                    applications['OpenPGP']?['admin_retries'] == 0)) &&
            !(method.startsWith('oath.') && original['key'] == 'password') &&
            !(method.startsWith('fido.') &&
                original['key'] == 'pin' &&
                !['fido.set_pin', 'fido.change_pin'].contains(method)))
          {
            ...Map<String, dynamic>.from(original as Map),
            if (method == 'oath.password' && original['key'] == 'new_password')
              'label': 'New password',
            if (original['key'] == 'new_key') 'generate': 'key',
            if (original['key'] == 'management_algorithm' &&
                (applications['PIV']?['slots'] as List? ?? []).any(
                  (r) => r['slot'] == '9b' && r['management_algorithm'] != null,
                ))
              'initial': (applications['PIV']!['slots'] as List)
                  .firstWhere((r) => r['slot'] == '9b')['management_algorithm']
                  .toString(),
            if (method == 'fido.exportable' && original['key'] == 'enabled')
              'initial': health['credential_exportable'] == true,
            if (method == 'fido.always_uv' && original['key'] == 'enabled')
              'initial': options['alwaysUv'] == true,
            if (method == 'fido.pin_complexity' && original['key'] == 'enabled')
              'initial': fido['pin_complexity_policy'] == true,
            if (method == 'fido.minimum_pin' && original['key'] == 'length')
              'initial': fido['min_pin_length']?.toString() ?? '4',
            if (method == 'openpgp.multiple_signatures' &&
                original['key'] == 'enabled')
              'initial':
                  applications['OpenPGP']?['multiple_signatures'] == true,
          },
      if ([
        'oath.password',
        'fido.set_pin',
        'fido.change_pin',
        'openpgp.change_pin',
        'piv.change_pin',
        'piv.change_puk',
        'piv.unblock',
      ].contains(method))
        input(
          'repeat_new',
          method == 'oath.password'
              ? 'Repeat new password'
              : 'Repeat new PIN / PUK',
          kind: 'secret',
        ),
    ];
  }

  Future<bool> perform(dynamic action, Map<String, dynamic> values) async {
    final method = action['method'] as String;
    if (values.containsKey('repeat_new') &&
        values['repeat_new'] !=
            values[method == 'oath.password' ? 'new_password' : 'pin'])
      throw ArgumentError('Passwords or PINs do not match');
    if (method == 'oath.password' &&
        (values['new_password'] as String? ?? '').isEmpty)
      throw ArgumentError('Enter a new OATH password');
    final params = <String, dynamic>{
      if (method.startsWith('fido.') &&
          ![
            'fido.set_pin',
            'fido.change_pin',
            'fido.reset',
            'fido.retries',
          ].contains(method))
        'pin': fidoPin.text,
      if (method.startsWith('oath.')) 'password': oathPassword.text,
      ...values,
    };
    final result = await run(method, params);
    if (result == null) return false;
    if (method.startsWith('fido.') && method != 'fido.list') {
      fidoPin.clear();
      await refreshDevice();
    }
    if (method == 'oath.password' || method == 'oath.reset') {
      oathPassword.clear();
      collections.remove('One-time passwords');
      codes.clear();
    }
    if (method.startsWith('oath.') && method != 'oath.calculate' ||
        method.startsWith('openpgp.') ||
        method.startsWith('piv.'))
      await loadApplication(section);
    if (method == 'oath.add')
      await run('oath.list', {'password': oathPassword.text});
    if (mounted) setState(() {});
    return true;
  }

  String pivSecurity(String slot, String fallback) {
    final rows = applications['PIV']?['slots'] as List? ?? [],
        row = rows.where((r) => r['slot'] == slot).firstOrNull;
    return row == null || row['factory_default'] == null
        ? security(fallback)
        : row['factory_default'] == true
        ? 'Factory default'
        : 'Changed';
  }

  Widget applicationStatus() {
    if (section == 'Passkeys')
      return Panel(
        title: 'FIDO configuration',
        trailing: IconButton(
          tooltip: 'Refresh',
          onPressed: busy ? null : () => loadApplication(section),
          icon: const Icon(Icons.refresh),
        ),
        child: Column(
          children: [
            Facts({
              'PIN': options['clientPin'] == null
                  ? 'Unavailable'
                  : options['clientPin'] == true
                  ? 'Set'
                  : 'Not set',
              'Always require verification': yes(options['alwaysUv']),
              'Minimum PIN length': fido['min_pin_length'],
              'Credential export': yes(health['credential_exportable']),
              'PIN complexity': yes(fido['pin_complexity_policy']),
              'PIN change required': yes(fido['force_pin_change']),
              'PIN retries': options['clientPin'] == true
                  ? fido['pin_retries']
                  : '—',
              'Remaining credential slots': fido['remaining_disc_creds'],
            }),
            if (options['clientPin'] == true)
              Padding(
                padding: const EdgeInsets.only(top: 12),
                child: TextField(
                  controller: fidoPin,
                  obscureText: true,
                  autocorrect: false,
                  enableSuggestions: false,
                  decoration: const InputDecoration(
                    labelText: 'FIDO PIN',
                    helperText: 'For passkey management and configuration',
                  ),
                ),
              ),
          ],
        ),
      );
    if (section == 'One-time passwords') {
      final info = applications[section];
      return Panel(
        title: 'OATH access',
        trailing: IconButton(
          tooltip: 'Refresh',
          onPressed: busy ? null : () => loadApplication(section),
          icon: const Icon(Icons.refresh),
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Text(
              info == null
                  ? 'Reading password status…'
                  : info['password_set'] == true
                  ? 'Password protection enabled'
                  : 'No OATH password set',
            ),
            if (info?['password_set'] == true)
              Padding(
                padding: const EdgeInsets.only(top: 16),
                child: Row(
                  children: [
                    Expanded(
                      child: TextField(
                        controller: oathPassword,
                        obscureText: true,
                        autocorrect: false,
                        enableSuggestions: false,
                        decoration: const InputDecoration(
                          labelText: 'OATH password',
                        ),
                      ),
                    ),
                    const SizedBox(width: 12),
                    FilledButton(
                      onPressed: busy || oathPassword.text.isEmpty
                          ? null
                          : () => run('oath.list', {
                              'password': oathPassword.text,
                            }),
                      child: const Text('Load accounts'),
                    ),
                  ],
                ),
              ),
          ],
        ),
      );
    }
    if (section == 'OpenPGP')
      return Panel(
        title: 'OpenPGP card',
        trailing: IconButton(
          tooltip: 'Refresh',
          onPressed: busy ? null : () => loadApplication(section),
          icon: const Icon(Icons.refresh),
        ),
        child: Facts({
          'Card state': applications[section] == null
              ? 'Unavailable'
              : applications[section]!['terminated'] == true
              ? 'Deactivated'
              : 'Active',
          'User PIN': security('openpgp_user_pin'),
          'Admin PIN': security('openpgp_admin_pin'),
          'User retries': applications[section]?['user_retries'],
          'Admin retries': applications[section]?['admin_retries'],
          'Reset retries': applications[section]?['reset_retries'],
          'Multiple signatures': yes(
            applications[section]?['multiple_signatures'],
          ),
          'KDF': yes(applications[section]?['kdf_enabled']),
          'Cardholder': applications[section]?['name'],
          'Login': applications[section]?['login'],
          'URL': applications[section]?['url'],
        }),
      );
    if (section == 'PIV')
      return Panel(
        title: 'PIV card',
        trailing: IconButton(
          tooltip: 'Refresh',
          onPressed: busy ? null : () => loadApplication(section),
          icon: const Icon(Icons.refresh),
        ),
        child: Facts({
          'PIN': pivSecurity('80', 'piv_pin'),
          'PUK': pivSecurity('81', 'piv_puk'),
          'Management key': pivSecurity('9b', 'piv_management_key'),
          for (final slot in applications[section]?['slots'] as List? ?? [])
            if (['80', '81'].contains(slot['slot']))
              '${slot['slot'] == '80' ? 'PIN' : 'PUK'} retries':
                  slot['retries'],
        }),
      );
    if (section == 'SSH')
      return Panel(
        title: 'SSH keys',
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Facts({
              'FIDO PIN': options['clientPin'] == true
                  ? 'Set'
                  : options['clientPin'] == false
                  ? 'Not set'
                  : 'Unavailable',
            }),
            keyView(
              (applications[section]?['keys'] as List? ?? [])
                      .where((k) => k['slot'] == 'authenticate')
                      .firstOrNull ??
                  {
                    'Key': applications[section] == null
                        ? 'Unavailable'
                        : 'Not set',
                  },
            ),
          ],
        ),
      );
    return const SizedBox.shrink();
  }

  void publicDetails(Map row) {
    void close() {
      if (mounted && !disposing)
        setState(() {
          prompt = null;
          cancelPrompt = null;
        });
    }

    setState(() {
      cancelPrompt = close;
      prompt = Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Align(
            alignment: Alignment.centerRight,
            child: TextButton.icon(
              onPressed: close,
              icon: const Icon(Icons.close),
              label: const Text('Close'),
            ),
          ),
          Panel(
            title: 'Public key',
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                if (row['pem'] is String) SelectableText(row['pem'] as String),
                if (row['ssh'] is String)
                  Padding(
                    padding: const EdgeInsets.symmetric(vertical: 16),
                    child: SelectableText(row['ssh'] as String),
                  ),
                Wrap(
                  spacing: 8,
                  children: [
                    if (row['pem'] is String)
                      OutlinedButton(
                        onPressed: () => copy(row['pem'] as String),
                        child: const Text('Copy PEM'),
                      ),
                    if (row['ssh'] is String)
                      OutlinedButton(
                        onPressed: () => copy(row['ssh'] as String),
                        child: const Text('Copy SSH'),
                      ),
                  ],
                ),
              ],
            ),
          ),
        ],
      );
    });
  }

  Widget keyView(Map row) => Column(
    crossAxisAlignment: CrossAxisAlignment.stretch,
    children: [
      resultView({
        for (final key in [
          'configured',
          'Key',
          'algorithm',
          'origin',
          'touch_policy',
          'pin_policy',
          'fingerprint',
        ])
          if (row.containsKey(key)) key: row[key],
      }),
      if (row['pem'] is String)
        Align(
          alignment: Alignment.centerLeft,
          child: TextButton.icon(
            onPressed: () => publicDetails(row),
            icon: const Icon(Icons.key_outlined),
            label: const Text('Public key'),
          ),
        ),
    ],
  );
  Future<void> removeOathPassword() async {
    if (!await confirm(
      'Remove OATH password?',
      'Remove password protection from OATH accounts',
    ))
      return;
    if (await run('oath.password', {
          'password': oathPassword.text,
          'new_password': '',
        }) ==
        null)
      return;
    oathPassword.clear();
    collections.remove('One-time passwords');
    codes.clear();
    await loadApplication('One-time passwords');
  }

  Widget credentialRows(List rows) => Column(
    children: [
      if (rows.isEmpty)
        const Padding(
          padding: EdgeInsets.all(24),
          child: Text('No passkeys stored'),
        ),
      for (final row in rows)
        Padding(
          padding: const EdgeInsets.only(bottom: 12),
          child: Panel(
            title: row['rp']['id'] as String? ?? '',
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Text(
                  row['user']['name'] as String? ??
                      row['user']['displayName'] as String? ??
                      '',
                ),
                keyView(row),
                Wrap(
                  spacing: 8,
                  children: [
                    TextButton(
                      onPressed: busy
                          ? null
                          : () async {
                              final p = await form('Edit passkey user', [
                                input(
                                  'name',
                                  'Username',
                                  initial: row['user']['name'] ?? '',
                                ),
                                input(
                                  'display_name',
                                  'Display name',
                                  initial: row['user']['displayName'] ?? '',
                                ),
                              ]);
                              if (p != null &&
                                  await run('fido.update_user', {
                                        ...p,
                                        'pin': fidoPin.text,
                                        'credential_id': row['credential_id'],
                                        'user_id': row['user']['id'],
                                      }) !=
                                      null)
                                await run('fido.list', {'pin': fidoPin.text});
                            },
                      child: const Text('Edit user'),
                    ),
                    TextButton(
                      onPressed: busy
                          ? null
                          : () async {
                              if (await confirm(
                                'Delete passkey?',
                                'Delete ${row['rp']['id']}',
                              )) {
                                if (await run('fido.delete', {
                                      'pin': fidoPin.text,
                                      'credential_id': row['credential_id'],
                                      'reference': row['reference'],
                                    }) !=
                                    null) {
                                  final list = await run('fido.list', {
                                    'pin': fidoPin.text,
                                  });
                                  if (list is List)
                                    collections['Passkeys'] = list;
                                  await refreshDevice();
                                }
                              }
                            },
                      child: const Text('Delete'),
                    ),
                  ],
                ),
              ],
            ),
          ),
        ),
    ],
  );
  final codes = <String, Map<String, dynamic>>{};
  int codeRemaining(String name) {
    final expiry = codes[name]?['expires_at'] as int?;
    return expiry == null
        ? 0
        : ((expiry - DateTime.now().millisecondsSinceEpoch + 999) ~/ 1000)
              .clamp(0, 30)
              .toInt();
  }

  Widget oathRows(List rows) => Column(
    children: [
      if (rows.isEmpty)
        const Padding(
          padding: EdgeInsets.all(24),
          child: Text('No OATH accounts'),
        ),
      for (final row in rows)
        Padding(
          padding: const EdgeInsets.only(bottom: 12),
          child: Panel(
            title: row['name'] as String,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Text(
                  '${row['type'].toString().toUpperCase()} · ${row['algorithm']}',
                ),
                if (codes[row['name']] != null)
                  SelectableText(
                    row['type'] == 'totp' &&
                            codeRemaining(row['name'] as String) == 0
                        ? 'Expired'
                        : codes[row['name']]!['code'] as String,
                    style: Theme.of(context).textTheme.headlineMedium,
                  ),
                if (row['type'] == 'totp' && codes[row['name']] != null)
                  Text(
                    '${codeRemaining(row['name'] as String)} seconds remaining',
                  ),
                Wrap(
                  spacing: 8,
                  runSpacing: 4,
                  children: [
                    FilledButton.tonal(
                      onPressed: busy
                          ? null
                          : () async {
                              final result = await run('oath.calculate', {
                                'name': row['name'],
                                'password': oathPassword.text,
                              });
                              if (result is Map && mounted)
                                setState(
                                  () => codes[row['name'] as String] =
                                      Map<String, dynamic>.from(result),
                                );
                            },
                      child: const Text('Calculate'),
                    ),
                    if (codes[row['name']] != null &&
                        (row['type'] != 'totp' ||
                            codeRemaining(row['name'] as String) > 0))
                      TextButton(
                        onPressed: () =>
                            copy(codes[row['name']]!['code'] as String),
                        child: const Text('Copy'),
                      ),
                    TextButton(
                      onPressed: busy
                          ? null
                          : () async {
                              final p = await form('Rename account', [
                                input('new_name', 'Name', initial: row['name']),
                              ]);
                              if (p != null &&
                                  await run('oath.rename', {
                                        ...p,
                                        'name': row['name'],
                                        'password': oathPassword.text,
                                      }) !=
                                      null) {
                                codes.remove(row['name']);
                                final list = await run('oath.list', {
                                  'password': oathPassword.text,
                                });
                                if (list is List) collections[section] = list;
                              }
                            },
                      child: const Text('Rename'),
                    ),
                    TextButton(
                      onPressed: busy
                          ? null
                          : () async {
                              if (await confirm(
                                    'Delete OATH account?',
                                    'Delete ${row['name']}',
                                  ) &&
                                  await run('oath.delete', {
                                        'name': row['name'],
                                        'password': oathPassword.text,
                                      }) !=
                                      null) {
                                codes.remove(row['name']);
                                final list = await run('oath.list', {
                                  'password': oathPassword.text,
                                });
                                if (list is List) collections[section] = list;
                              }
                            },
                      child: const Text('Delete'),
                    ),
                  ],
                ),
              ],
            ),
          ),
        ),
    ],
  );
  String? unavailable(dynamic action) {
    final method = action['method'] as String;
    if (selectedDevice == null && method != 'ssh.inspect')
      return 'Connect an S3Key to use this operation.';
    if (method == 'ssh.create_sk' && options['clientPin'] != true)
      return 'Set a FIDO PIN before creating an SSH security key.';
    if (method.startsWith('ssh.openpgp_') &&
        applications['SSH']?['terminated'] == true)
      return 'Reset OpenPGP to reactivate the card.';
    if (method.startsWith('oath.') && method != 'oath.reset') {
      if (applications['One-time passwords'] == null)
        return 'OATH status is unavailable.';
      if (applications['One-time passwords']!['password_set'] == true &&
          oathPassword.text.isEmpty)
        return 'Enter the OATH password above.';
    }
    if (method.startsWith('fido.') &&
        !['fido.reset', 'fido.set_pin', 'fido.change_pin'].contains(method)) {
      if (options['clientPin'] != true) return 'Set a FIDO PIN first.';
      if (fido['pin_retries'] == 0) return 'FIDO PIN is blocked.';
      if (fidoPin.text.isEmpty) return 'Enter the FIDO PIN above.';
    }
    if (method.startsWith('openpgp.') &&
        method != 'openpgp.reset' &&
        applications['OpenPGP']?['terminated'] == true)
      return 'Reset OpenPGP to reactivate the card.';
    if (method == 'piv.reset') {
      final slots = applications['PIV']?['slots'] as List? ?? [];
      if (![
        '80',
        '81',
      ].every((id) => slots.any((s) => s['slot'] == id && s['retries'] == 0)))
        return 'PIV reset requires both PIN and PUK to be blocked.';
    }
    return null;
  }

  Widget management() {
    if (selectedDevice == null && section != 'SSH') return deviceRequired;
    final groups = section == 'One-time passwords'
        ? ['Accounts', 'Security']
        : section == 'Passkeys'
        ? ['Accounts', 'Security']
        : section == 'SSH'
        ? ['Keys']
        : ['Keys', 'Security', if (section == 'OpenPGP') 'Card'];
    final tab = groups.contains(managementTab) ? managementTab : groups.first;
    final rows = catalog[section] as List? ?? [],
        filtered = rows.where((action) {
          final method = action['method'] as String;
          if (method.endsWith('.info') ||
              [
                'fido.retries',
                'fido.update_user',
                'fido.delete',
                'oath.list',
                'oath.calculate',
                'oath.rename',
                'oath.delete',
              ].contains(method))
            return false;
          if (section == 'Passkeys') {
            if (method == 'fido.list') return false;
            if (method == 'fido.set_pin' && options['clientPin'] != false ||
                method == 'fido.change_pin' && options['clientPin'] != true)
              return false;
            return tab == 'Security';
          }
          if (section == 'One-time passwords')
            return tab == 'Accounts'
                ? method == 'oath.add'
                : method != 'oath.add';
          return actionGroup(action) == tab || section == 'SSH';
        }).toList();
    return ListView(
      children: [
        applicationStatus(),
        if (applicationErrors[section] != null)
          Padding(
            padding: const EdgeInsets.only(top: 16),
            child: message(applicationErrors[section]!, failure: true),
          ),
        const SizedBox(height: 16),
        Wrap(
          spacing: 8,
          runSpacing: 8,
          children: [
            for (final value in groups)
              ChoiceChip(
                label: Text(value),
                selected: tab == value,
                onSelected: busy
                    ? null
                    : (_) => setState(() => managementTab = value),
              ),
          ],
        ),
        const SizedBox(height: 20),
        if (section == 'One-time passwords' &&
            tab == 'Security' &&
            applications[section]?['password_set'] == true)
          Padding(
            padding: const EdgeInsets.only(bottom: 16),
            child: Align(
              alignment: Alignment.centerLeft,
              child: OutlinedButton(
                onPressed: busy || oathPassword.text.isEmpty
                    ? null
                    : removeOathPassword,
                child: const Text('Remove password'),
              ),
            ),
          ),
        if (section == 'Passkeys' && tab == 'Accounts') ...[
          credentialArchive(),
          const SizedBox(height: 16),
          Wrap(
            spacing: 12,
            children: [
              FilledButton.icon(
                onPressed:
                    busy ||
                        options['clientPin'] != true ||
                        fidoPin.text.isEmpty ||
                        fido['pin_retries'] == 0
                    ? null
                    : () => run('fido.list', {'pin': fidoPin.text}),
                icon: const Icon(Icons.refresh),
                label: const Text('Load passkeys'),
              ),
              if (options['clientPin'] == false)
                TextButton(
                  onPressed: () => setState(() => managementTab = 'Security'),
                  child: const Text('Set a FIDO PIN'),
                ),
            ],
          ),
          const SizedBox(height: 16),
          if (collections['Passkeys'] != null)
            credentialRows(collections['Passkeys']!),
        ],
        if (section == 'One-time passwords' &&
            tab == 'Accounts' &&
            collections[section] != null)
          oathRows(collections[section]!),
        if (section == 'OpenPGP' && tab == 'Keys') ...[
          PanelGrid(
            children: [
              for (final slot in ['sign', 'decrypt', 'authenticate', 'attest'])
                Panel(
                  title: {
                    'sign': 'Signing',
                    'decrypt': 'Decryption',
                    'authenticate': 'Authentication',
                    'attest': 'Attestation',
                  }[slot]!,
                  child: keyView(
                    (applications[section]?['keys'] as List? ?? [])
                            .where((key) => key['slot'] == slot)
                            .firstOrNull ??
                        {
                          'Key': applications[section] == null
                              ? 'Unavailable'
                              : 'Not set',
                        },
                  ),
                ),
            ],
          ),
          const SizedBox(height: 20),
        ],
        if (section == 'PIV' && tab == 'Keys') ...[
          PanelGrid(
            children: [
              for (final slot in applications[section]?['slots'] as List? ?? [])
                if (!['80', '81', '9b'].contains(slot['slot']))
                  Panel(title: 'Slot ${slot['slot']}', child: keyView(slot)),
            ],
          ),
          const SizedBox(height: 20),
        ],
        PanelGrid(
          children: [
            for (final action in filtered)
              if (section == 'Passkeys' &&
                  options['clientPin'] != true &&
                  !['fido.set_pin', 'fido.reset'].contains(action['method']))
                Panel(
                  title: action['title'] as String,
                  child: const Text('Set a FIDO PIN to configure this option.'),
                )
              else if (action['method'] == 'oath.add')
                OtpFields(
                  key: ValueKey('$section-${action['title']}'),
                  title: action['title'] as String,
                  fields: actionFields(action),
                  hint: unavailable(action),
                  busy: busy || unavailable(action) != null,
                  button: 'Add account',
                  submit: (p) =>
                      perform(action, {...p, 'reject_existing': true}),
                )
              else
                InlineFields(
                  key: ValueKey(
                    '$section-${action['title']}-${applications[section]?['password_set']}',
                  ),
                  title:
                      action['method'] == 'oath.password' &&
                          applications[section]?['password_set'] == false
                      ? 'Set OATH password'
                      : action['title'] as String,
                  fields: actionFields(action),
                  hint: unavailable(action),
                  busy: busy || unavailable(action) != null,
                  destructive: action['destructive'] == true,
                  button: action['method'] == 'oath.add'
                      ? 'Add account'
                      : 'Apply',
                  generate: generate,
                  submit: (p) => perform(action, p),
                ),
          ],
        ),
        if (output != null &&
            output is! List &&
            !['One-time passwords', 'Passkeys'].contains(section))
          Padding(
            padding: const EdgeInsets.only(top: 20),
            child: Panel(title: 'Result', child: resultView(output)),
          ),
      ],
    );
  }

  String label(String key) =>
      {
        'alwaysUv': 'Always require verification',
        'clientPin': 'FIDO PIN',
        'factory_default': 'Factory default',
        'fingerprint_sha256': 'SHA-256 fingerprint',
        'touch_policy': 'Touch policy',
        'pin_policy': 'PIN policy',
        'ssh_public': 'SSH public key',
      }[key] ??
      key.replaceAll('_', ' ');
  Widget resultView(dynamic value, [String name = '']) {
    if (value is Map)
      return Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          if (name.isNotEmpty)
            Text(name, style: Theme.of(context).textTheme.titleSmall),
          Facts({
            for (final e in value.entries)
              if (e.key != 'download' &&
                  !(e.key == 'spki' && value['pem'] != null) &&
                  e.value is! Map &&
                  e.value is! List)
                e.key == 'configured'
                    ? 'Key'
                    : label(e.key.toString()): e.key == 'configured'
                    ? e.value == true
                          ? 'Set'
                          : 'Not set'
                    : e.key == 'touch_policy'
                    ? (section == 'OpenPGP'
                              ? {0: 'Off', 1: 'On', 2: 'Fixed'}
                              : {
                                  1: 'Never',
                                  2: 'Always',
                                  3: 'Cached',
                                })[e.value] ??
                          e.value
                    : e.key == 'pin_policy'
                    ? {
                            1: 'Never',
                            2: 'Once per session',
                            3: 'Always',
                          }[e.value] ??
                          e.value
                    : e.value is bool
                    ? e.value == true
                          ? 'Yes'
                          : 'No'
                    : e.value,
          }),
          for (final e in value.entries)
            if (e.key != 'download' && (e.value is Map || e.value is List))
              resultView(e.value, label(e.key.toString())),
        ],
      );
    if (value is List) {
      if (value.every((v) => v is! Map && v is! List))
        return Facts({name: value.join(', ')});
      return Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          for (final row in value)
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 8),
              child: resultView(row, name),
            ),
        ],
      );
    }
    return Facts({name: value});
  }

  Widget settingsView() => ListView(
    children: [
      InlineFields(
        title: 'Vault and autofill',
        fields: [
          input(
            'timeout',
            'Lock after inactivity (minutes, 0 = never)',
            kind: 'int',
            initial: backend.settings.timeoutMinutes,
          ),
          input(
            'clipboard',
            'Clear clipboard after (seconds)',
            kind: 'int',
            initial: backend.settings.clipboardSeconds,
          ),
          {
            ...input(
              'matching',
              'Default URI matching',
              initial: backend.settings.uriMode,
              choices: uriModes.keys
                  .where((key) => !['default', 'regex'].contains(key))
                  .toList(),
            ),
            'labels': uriModes,
          },
          {
            ...input(
              'domains',
              'Equivalent domains (comma-separated, one group per line)',
              initial: backend.settings.domainRules,
            ),
            'lines': 3,
          },
          input(
            'totp',
            'Include linked TOTP during autofill',
            kind: 'bool',
            initial: backend.settings.includeTotp,
          ),
          if (Platform.isLinux) ...[
            input(
              'tray',
              'Close window to tray',
              kind: 'bool',
              initial: backend.settings.closeToTray,
            ),
            input(
              'hide',
              'Lock when window is hidden or minimized',
              kind: 'bool',
              initial: backend.settings.lockOnHide,
            ),
          ],
        ],
        submit: (values) async {
          final minutes = values['timeout'] as int,
              seconds = values['clipboard'] as int;
          if (minutes < 0 || minutes > 1440 || seconds < 1 || seconds > 300)
            throw ArgumentError(
              'Choose 0–1440 minutes and 1–300 clipboard seconds',
            );
          equivalentDomains(values['domains'] as String);
          backend.settings.domainRules = values['domains'] as String;
          backend.settings.timeoutMinutes = minutes;
          backend.settings.clipboardSeconds = seconds;
          backend.settings.uriMode = values['matching'] as String;
          backend.settings.includeTotp = values['totp'] == true;
          if (Platform.isLinux) {
            backend.settings.closeToTray = values['tray'] == true;
            backend.settings.lockOnHide = values['hide'] == true;
          }
          await backend.settings.save();
          backend.manager.vault.setTimeout(Duration(minutes: minutes));
          notice('Settings saved');
          return true;
        },
      ),
      if (Platform.isLinux)
        Padding(
          padding: const EdgeInsets.only(top: 16),
          child: Panel(
            title: 'Desktop',
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  desktop?.available == true ? 'System tray available' : 'System tray unavailable; closing exits the application',
                ),
                const SizedBox(height: 12),
                OutlinedButton(
                  onPressed: quit,
                  child: const Text('Quit S3Key'),
                ),
              ],
            ),
          ),
        ),
    ],
  );
  Widget credentialArchive() => PanelGrid(
    children: [
      for (final importing in [true, false])
        InlineFields(
          title: importing ? 'Import S3KA archive' : 'Export S3KA archive',
          hint: importing
              ? 'Import is independent of the credential-export setting.'
              : '${applications['Archive']?['eligible'] ?? '—'} exportable credentials · ${applications['Archive']?['large_blob_bytes'] ?? '—'} Large Blob bytes',
          busy:
              busy ||
              options['clientPin'] != true ||
              fidoPin.text.isEmpty ||
              !importing &&
                  applications['Archive']?['eligible'] == 0 &&
                  applications['Archive']?['large_blob_bytes'] == 17,
          fields: [
            if (importing)
              {
                ...input('data', 'S3KA archive', kind: 'file'),
                'max_bytes': 4194304,
              },
            input('password', 'Archive password', kind: 'secret'),
            if (!importing)
              input('repeat', 'Repeat archive password', kind: 'secret'),
          ],
          button: importing ? 'Import' : 'Export',
          submit: (p) async {
            if (!importing && p['password'] != p['repeat'])
              throw ArgumentError('Passwords do not match');
            final result = await run(
              importing ? 'fido.archive_import' : 'fido.archive_export',
              {...p, 'pin': fidoPin.text},
            );
            if (result == null) return false;
            if (importing) {
              collections.remove('Passkeys');
              await refreshDevice();
              await loadApplication('Passkeys');
            }
            return true;
          },
        ),
    ],
  );
  Future<void> navigate(String name) async {
    if (busy) return;
    cancelPrompt?.call();
    setState(() {
      section = name;
      managementTab = name == 'Passkeys' || name == 'One-time passwords'
          ? 'Accounts'
          : 'Keys';
      error = '';
    });
    if (name == 'Vault')
      await refresh();
    else if (name == 'Overview' && selectedDevice != null)
      await refreshOverview();
    else
      await loadApplication(name);
  }

  Widget navigation(bool wide) => ListView(
    children: [
      const Padding(
        padding: EdgeInsets.fromLTRB(20, 32, 20, 24),
        child: Text(
          'S3Key',
          style: TextStyle(fontSize: 28, fontWeight: FontWeight.bold),
        ),
      ),
      for (final name in [
        'Overview',
        'Vault',
        ...catalog.keys,
        'Generator',
        'Settings',
      ])
        Padding(
          padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 2),
          child: ListTile(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(12),
            ),
            selected: section == name,
            title: Text(name),
            leading: Icon(
              {
                'Overview': Icons.dashboard_outlined,
                'Vault': Icons.lock_outline,
                'Passkeys': Icons.key_outlined,
                'One-time passwords': Icons.timer_outlined,
                'OpenPGP': Icons.vpn_key_outlined,
                'PIV': Icons.badge_outlined,
                'SSH': Icons.terminal,
                'Generator': Icons.casino_outlined,
                'Settings': Icons.settings_outlined,
              }[name],
            ),
            onTap: busy
                ? null
                : () {
                    if (!wide) Navigator.pop(context);
                    navigate(name);
                  },
          ),
        ),
    ],
  );
  @override
  Widget build(BuildContext context) {
    final wide = MediaQuery.sizeOf(context).width >= 1000;
    final content = section == 'Overview'
        ? overview()
        : section == 'Vault'
        ? vaultView()
        : section == 'Settings'
        ? settingsView()
        : section == 'Generator'
        ? ListView(
            children: [
              GeneratorPanel(
                generate: generate,
                copy: copy,
                settings: backend.settings,
              ),
            ],
          )
        : management();
    final body = !ready
        ? const Center(child: CircularProgressIndicator())
        : Padding(
            padding: EdgeInsets.all(wide ? 24 : 16),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                if (error.isNotEmpty)
                  Row(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Expanded(child: message(error, failure: true)),
                      IconButton(
                        tooltip: 'Dismiss',
                        onPressed: () => setState(() => error = ''),
                        icon: const Icon(Icons.close),
                      ),
                    ],
                  ),
                if (prompt != null && wide)
                  Expanded(
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        Expanded(child: content),
                        const SizedBox(width: 20),
                        SizedBox(
                          width: prompt is VaultEditor ? 520 : 360,
                          child: SingleChildScrollView(child: prompt!),
                        ),
                      ],
                    ),
                  )
                else if (prompt != null)
                  Expanded(child: SingleChildScrollView(child: prompt!))
                else
                  Expanded(child: content),
              ],
            ),
          );
    return UserActivity(
      changed: backend.activity,
      child: Listener(
        onPointerDown: (_) => backend.activity(),
        onPointerMove: (_) => backend.activity(),
        onPointerSignal: (_) => backend.activity(),
        child: Focus(
          onKeyEvent: (_, event) {
            backend.activity();
            return KeyEventResult.ignored;
          },
          child: Scaffold(
            appBar: AppBar(
              title: Text(section),
              actions: [
                if (selectedDevice != null &&
                    MediaQuery.sizeOf(context).width >= 650)
                  Padding(
                    padding: const EdgeInsets.symmetric(horizontal: 12),
                    child: Center(
                      child: Text(
                        health.isEmpty
                            ? 'Status unavailable'
                            : 'S3Key · ${firmwareLabel(health['firmware'])}',
                      ),
                    ),
                  ),
                if (busy)
                  const Padding(
                    padding: EdgeInsets.all(16),
                    child: SizedBox(
                      width: 20,
                      height: 20,
                      child: CircularProgressIndicator(strokeWidth: 2),
                    ),
                  ),
                if (vault['unlocked'] == true)
                  IconButton(
                    onPressed: () => vaultAction('lock'),
                    tooltip: 'Lock vault',
                    icon: const Icon(Icons.lock_outline),
                  ),
              ],
            ),
            drawer: wide ? null : Drawer(child: navigation(false)),
            body: SafeArea(
              child: Row(
                children: [
                  if (wide) SizedBox(width: 220, child: navigation(true)),
                  if (wide) const VerticalDivider(width: 1),
                  Expanded(child: body),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}

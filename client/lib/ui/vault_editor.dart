// SPDX-License-Identifier: GPL-3.0-or-later
import 'package:material_ui/material_ui.dart';

import '../core/uri_match.dart';
import '../core/status.dart';
import 'widgets.dart';
import 'otp_fields.dart';

class VaultEditor extends StatefulWidget {
  final Map<String, dynamic> entry;
  final List<Map<String, dynamic>> folders;
  final bool existing, oathOnly;
  final Map<String, dynamic>? importedOtp;
  final Future<List<Map<String, dynamic>>> Function(String)? loadOath;
  final Future<Map<String, dynamic>> Function(Map<String, dynamic>)? createOath;
  final Future<Map<String, dynamic>> Function() reveal;
  final Future<String> Function() generate;
  final Future<String> Function(String) createFolder;
  final SubmitAction save;
  final VoidCallback cancel;
  const VaultEditor({
    super.key,
    required this.entry,
    required this.folders,
    required this.existing,
    required this.reveal,
    required this.generate,
    required this.createFolder,
    required this.save,
    required this.cancel,
    this.oathOnly = false,
    this.loadOath,
    this.createOath,
    this.importedOtp,
  });
  @override
  State<VaultEditor> createState() => _VaultEditorState();
}

class _VaultEditorState extends State<VaultEditor> {
  final controls = <String, TextEditingController>{},
      addresses = <TextEditingController>[],
      modes = <String>[];
  final folderName = TextEditingController();
  late List<Map<String, dynamic>> folders;
  late String folder, oath;
  bool oathBusy = false,
      loaded = false,
      visible = false,
      busy = false,
      addingFolder = false;
  String error = '';
  bool get login => widget.entry['type'] == 'login';
  @override
  void initState() {
    super.initState();
    folders = List.of(widget.folders);
    folder = widget.entry['folder'] as String? ?? '';
    oath = widget.entry['oath'] as String? ?? '';
    loaded = !widget.existing;
    for (final name in ['name', 'username', 'password', 'notes']) {
      controls[name] = TextEditingController(
        text: widget.entry[name] as String? ?? '',
      );
    }
    for (final rule in widget.entry['uris'] as List? ?? []) {
      addresses.add(TextEditingController(text: rule['uri'] as String));
      modes.add(rule['match'] as String);
    }
  }

  @override
  void dispose() {
    for (final control in [...controls.values, ...addresses, folderName]) {
      control.clear();
      control.dispose();
    }
    widget.importedOtp?.clear();
    super.dispose();
  }

  Future<void> action(Future<void> Function() work) async {
    setState(() {
      busy = true;
      error = '';
    });
    try {
      await work();
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      if (mounted) setState(() => busy = false);
    }
  }

  Widget input(
    String name,
    String label, {
    bool secret = false,
    int lines = 1,
  }) => Padding(
    padding: const EdgeInsets.only(bottom: 12),
    child: TextField(
      onChanged: (_) => UserActivity.touch(context),
      controller: controls[name],
      enabled: !busy,
      obscureText: secret && !visible,
      autocorrect: false,
      enableSuggestions: false,
      maxLines: lines,
      decoration: InputDecoration(
        labelText: label,
        suffixIcon: secret
            ? Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  IconButton(
                    tooltip: 'Generate password',
                    onPressed: busy
                        ? null
                        : () => action(() async {
                            final value = await widget.generate();
                            if (mounted) controls['password']!.text = value;
                          }),
                    icon: const Icon(Icons.refresh),
                  ),
                  IconButton(
                    tooltip: visible ? 'Hide password' : 'Show password',
                    onPressed: () => setState(() => visible = !visible),
                    icon: Icon(
                      visible
                          ? Icons.visibility_off_outlined
                          : Icons.visibility_outlined,
                    ),
                  ),
                ],
              )
            : null,
      ),
    ),
  );
  @override
  Widget build(BuildContext context) => Panel(
    title: widget.oathOnly
        ? 'OATH link'
        : widget.existing
        ? 'Edit ${widget.entry['type']}'
        : 'New ${widget.entry['type']}',
    child: Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (!widget.oathOnly) input('name', 'Name'),
        if (login && !widget.oathOnly) ...[
          input('username', 'Username'),
          if (!loaded)
            OutlinedButton.icon(
              onPressed: busy
                  ? null
                  : () => action(() async {
                      final data = await widget.reveal();
                      try {
                        if (mounted)
                          setState(() {
                            controls['password']!.text =
                                data['password'] as String? ?? '';
                            controls['notes']!.text =
                                data['notes'] as String? ?? '';
                            loaded = true;
                          });
                      } finally {
                        data.clear();
                      }
                    }),
              icon: const Icon(Icons.lock_open),
              label: const Text('Load password and notes'),
            )
          else ...[
            input('password', 'Password', secret: true),
            input('notes', 'Notes', lines: 3),
          ],
          const SizedBox(height: 16),
          const Text('Websites and applications'),
          for (var i = 0; i < addresses.length; i++)
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 8),
              child: Column(
                children: [
                  Row(
                    children: [
                      Expanded(
                        child: TextField(
                          onChanged: (_) => UserActivity.touch(context),
                          controller: addresses[i],
                          enabled: !busy,
                          autocorrect: false,
                          decoration: InputDecoration(
                            labelText: 'URI ${i + 1}',
                          ),
                        ),
                      ),
                      IconButton(
                        tooltip: 'Remove URI',
                        onPressed: busy
                            ? null
                            : () => setState(() {
                                addresses.removeAt(i).dispose();
                                modes.removeAt(i);
                              }),
                        icon: const Icon(Icons.remove_circle_outline),
                      ),
                    ],
                  ),
                  const SizedBox(height: 8),
                  DropdownButtonFormField<String>(
                    key: ValueKey(addresses[i]),
                    initialValue: modes[i],
                    decoration: const InputDecoration(
                      labelText: 'Match detection',
                    ),
                    items: [
                      for (final e in uriModes.entries)
                        DropdownMenuItem(value: e.key, child: Text(e.value)),
                    ],
                    onChanged: busy
                        ? null
                        : (value) => setState(() => modes[i] = value!),
                  ),
                  if (['prefix', 'regex'].contains(modes[i]))
                    const Padding(
                      padding: EdgeInsets.only(top: 8),
                      child: Text(
                        'Check this rule carefully: it can match more addresses than intended.',
                      ),
                    ),
                ],
              ),
            ),
          Align(
            alignment: Alignment.centerLeft,
            child: TextButton.icon(
              onPressed: busy || addresses.length >= 8
                  ? null
                  : () => setState(() {
                      addresses.add(TextEditingController());
                      modes.add('default');
                    }),
              icon: const Icon(Icons.add_link),
              label: const Text('Add URI'),
            ),
          ),
          const SizedBox(height: 12),
          DropdownButtonFormField<String>(
            key: ValueKey('folder-$folder-${folders.length}'),
            initialValue: folder,
            isExpanded: true,
            decoration: const InputDecoration(labelText: 'Folder'),
            items: [
              const DropdownMenuItem(value: '', child: Text('No folder')),
              for (final row in folders)
                DropdownMenuItem(
                  value: row['id'] as String,
                  child: Text(row['name'] as String),
                ),
            ],
            onChanged: busy ? null : (value) => setState(() => folder = value!),
          ),
          if (addingFolder)
            Row(
              children: [
                Expanded(
                  child: TextField(
                    onChanged: (_) => UserActivity.touch(context),
                    controller: folderName,
                    decoration: const InputDecoration(labelText: 'New folder'),
                  ),
                ),
                IconButton(
                  tooltip: 'Create folder',
                  onPressed: busy
                      ? null
                      : () => action(() async {
                          final name = folderName.text.trim(),
                              id = await widget.createFolder(name);
                          if (mounted)
                            setState(() {
                              folders.add({'id': id, 'name': name});
                              folder = id;
                              addingFolder = false;
                              folderName.clear();
                            });
                        }),
                  icon: const Icon(Icons.check),
                ),
                IconButton(
                  tooltip: 'Cancel folder',
                  onPressed: busy
                      ? null
                      : () => setState(() => addingFolder = false),
                  icon: const Icon(Icons.close),
                ),
              ],
            )
          else
            Align(
              alignment: Alignment.centerLeft,
              child: TextButton.icon(
                onPressed: busy
                    ? null
                    : () => setState(() => addingFolder = true),
                icon: const Icon(Icons.create_new_folder_outlined),
                label: const Text('New folder'),
              ),
            ),
        ],
        if (login && widget.loadOath != null && widget.createOath != null)
          OathLinkPicker(
            reference: oath,
            importedOtp: widget.importedOtp,
            suggestedName: controls['name']!.text,
            disabled: busy,
            load: widget.loadOath!,
            create: widget.createOath!,
            onChanged: (value) => setState(() => oath = value),
            onBusy: (value) {
              if (mounted) setState(() => oathBusy = value);
            },
          ),
        if (error.isNotEmpty)
          Text(
            error,
            style: TextStyle(color: Theme.of(context).colorScheme.error),
          ),
        const SizedBox(height: 16),
        Wrap(
          alignment: WrapAlignment.end,
          spacing: 8,
          runSpacing: 8,
          children: [
            OutlinedButton(
              onPressed: busy || oathBusy ? null : widget.cancel,
              child: const Text('Cancel'),
            ),
            FilledButton(
              onPressed: busy || oathBusy
                  ? null
                  : () => action(() async {
                      final row = widget.oathOnly
                          ? {...widget.entry, 'oath': oath}
                          : {
                              ...widget.entry,
                              'name': controls['name']!.text.trim(),
                              if (login) ...{
                                'username': controls['username']!.text,
                                'oath': oath,
                                'folder': folder,
                                'uris': [
                                  for (var i = 0; i < addresses.length; i++)
                                    {
                                      'uri': addresses[i].text.trim(),
                                      'match': modes[i],
                                    },
                                ],
                                if (loaded) ...{
                                  'password': controls['password']!.text,
                                  'notes': controls['notes']!.text,
                                },
                              },
                            };
                      await widget.save(row);
                    }),
              child: Text(busy ? 'Saving…' : 'Save'),
            ),
          ],
        ),
      ],
    ),
  );
}

class OathLinkPicker extends StatefulWidget {
  final String reference, suggestedName;
  final Map<String, dynamic>? importedOtp;
  final bool disabled;
  final Future<List<Map<String, dynamic>>> Function(String) load;
  final Future<Map<String, dynamic>> Function(Map<String, dynamic>) create;
  final ValueChanged<String> onChanged;
  final ValueChanged<bool> onBusy;
  const OathLinkPicker({
    super.key,
    required this.reference,
    this.importedOtp,
    required this.suggestedName,
    required this.disabled,
    required this.load,
    required this.create,
    required this.onChanged,
    required this.onBusy,
  });
  @override
  State<OathLinkPicker> createState() => _OathLinkPickerState();
}

class _OathLinkPickerState extends State<OathLinkPicker> {
  final password = TextEditingController();
  List<Map<String, dynamic>> accounts = [];
  bool busy = false, adding = false, loaded = false;
  String error = '', created = '';
  @override
  void initState() {
    super.initState();
    adding = widget.importedOtp != null;
  }

  @override
  void dispose() {
    password.clear();
    password.dispose();
    super.dispose();
  }

  Future<void> action(Future<void> Function() work) async {
    setState(() {
      busy = true;
      error = '';
    });
    widget.onBusy(true);
    try {
      await work();
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      if (mounted) {
        setState(() => busy = false);
        widget.onBusy(false);
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    final enabled = !busy && !widget.disabled,
        choices = <String, String>{
          '': 'None',
          for (final row in accounts.where((row) => row['type'] == 'totp'))
            row['reference'] as String: row['name'] as String,
        };
    if (widget.reference.isNotEmpty && !choices.containsKey(widget.reference))
      choices[widget.reference] = loaded
          ? 'Current link (unavailable or not TOTP)'
          : 'Current linked account';
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        const SizedBox(height: 16),
        const Text('Linked OATH account (TOTP)'),
        const SizedBox(height: 8),
        TextField(
          controller: password,
          enabled: enabled,
          obscureText: true,
          autocorrect: false,
          enableSuggestions: false,
          onChanged: (_) => UserActivity.touch(context),
          decoration: const InputDecoration(
            labelText: 'OATH password (if set)',
          ),
        ),
        const SizedBox(height: 8),
        DropdownButtonFormField<String>(
          key: ValueKey('oath-${widget.reference}-${choices.keys.join(',')}'),
          initialValue: widget.reference,
          isExpanded: true,
          decoration: const InputDecoration(labelText: 'Linked TOTP'),
          items: [
            for (final item in choices.entries)
              DropdownMenuItem(
                value: item.key,
                child: Text(item.value, overflow: TextOverflow.ellipsis),
              ),
          ],
          onChanged: enabled ? (value) => widget.onChanged(value!) : null,
        ),
        Wrap(
          spacing: 8,
          children: [
            TextButton.icon(
              onPressed: enabled
                  ? () => action(() async {
                      final rows = await widget.load(password.text);
                      if (mounted)
                        setState(() {
                          accounts = rows;
                          loaded = true;
                        });
                    })
                  : null,
              icon: const Icon(Icons.refresh),
              label: const Text('Load accounts'),
            ),
            TextButton.icon(
              onPressed: enabled
                  ? () => setState(() => adding = !adding)
                  : null,
              icon: const Icon(Icons.add),
              label: Text(adding ? 'Cancel new TOTP' : 'New TOTP account'),
            ),
          ],
        ),
        if (adding)
          OtpFields(
            title: 'Create TOTP account',
            totpOnly: true,
            imported: widget.importedOtp,
            hint: 'The account is stored on S3Key immediately. Save the login to keep the link. TOTP uses a 30-second period.',
            busy: !enabled,
            button: 'Create and select',
            fields: [
              {
                'key': 'name',
                'label': 'Account name',
                'initial': widget.suggestedName,
              },
              {'key': 'secret', 'label': 'Secret (base32)', 'kind': 'secret'},
              {
                'key': 'algorithm',
                'label': 'Algorithm',
                'initial': 'sha1',
                'choices': ['sha1', 'sha256', 'sha512'],
              },
              {'key': 'digits', 'label': 'Digits', 'kind': 'int', 'initial': 6},
              {
                'key': 'touch',
                'label': 'Require touch',
                'kind': 'bool',
                'initial': true,
              },
            ],
            submit: (params) async {
              var success = false;
              await action(() async {
                final row = await widget.create({
                  ...params,
                  'password': password.text,
                });
                if (!mounted) return;
                setState(() {
                  accounts = [
                    ...accounts.where(
                      (item) => item['reference'] != row['reference'],
                    ),
                    row,
                  ];
                  created = row['name'] as String;
                  adding = false;
                });
                widget.onChanged(row['reference'] as String);
                success = true;
              });
              return success;
            },
          ),
        if (created.isNotEmpty)
          Text('Created $created on S3Key. Save to apply the selected link.'),
        if (error.isNotEmpty)
          Text(
            error,
            style: TextStyle(color: Theme.of(context).colorScheme.error),
          ),
      ],
    );
  }
}

class LoginPicker extends StatefulWidget {
  final List<Map<String, dynamic>> entries;
  final Set<int> matching;
  final String target;
  final void Function(int?) select;
  const LoginPicker({
    super.key,
    required this.entries,
    required this.matching,
    required this.target,
    required this.select,
  });
  @override
  State<LoginPicker> createState() => _LoginPickerState();
}

class _LoginPickerState extends State<LoginPicker> {
  final search = TextEditingController();
  bool all = false;
  @override
  void dispose() {
    search.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final rows =
        widget.entries
            .where(
              (row) =>
                  (all ||
                      search.text.isNotEmpty ||
                      widget.matching.contains(row['slot'])) &&
                  '${row['name']} ${row['username']} ${entryUris(row)}'
                      .toLowerCase()
                      .contains(search.text.toLowerCase()),
            )
            .toList()
          ..sort(
            (a, b) => (widget.matching.contains(b['slot']) ? 1 : 0).compareTo(
              widget.matching.contains(a['slot']) ? 1 : 0,
            ),
          );
    return Panel(
      title: 'Fill ${widget.target}',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          TextField(
            controller: search,
            onChanged: (_) {
              UserActivity.touch(context);
              setState(() {});
            },
            decoration: const InputDecoration(
              prefixIcon: Icon(Icons.search),
              labelText: 'Search all logins',
            ),
          ),
          const SizedBox(height: 12),
          Wrap(
            spacing: 8,
            children: [
              ChoiceChip(
                label: Text('Matching (${widget.matching.length})'),
                selected: !all,
                onSelected: (_) => setState(() => all = false),
              ),
              ChoiceChip(
                label: const Text('All logins'),
                selected: all,
                onSelected: (_) => setState(() => all = true),
              ),
            ],
          ),
          if (rows.isEmpty)
            const Padding(
              padding: EdgeInsets.symmetric(vertical: 16),
              child: Text(
                'No matching logins. Choose All logins or search your vault.',
              ),
            ),
          for (final row in rows)
            ListTile(
              title: Text(row['name'] as String),
              subtitle: Text(
                '${row['username'] ?? ''}${widget.matching.contains(row['slot']) ? '' : ' · Other login'}',
              ),
              trailing: const Icon(Icons.arrow_forward),
              onTap: () => widget.select(row['slot'] as int),
            ),
          Align(
            alignment: Alignment.centerRight,
            child: TextButton(
              onPressed: () => widget.select(null),
              child: const Text('Cancel'),
            ),
          ),
        ],
      ),
    );
  }
}

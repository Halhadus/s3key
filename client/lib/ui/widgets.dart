// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';

import 'package:file_selector/file_selector.dart';
import 'package:material_ui/material_ui.dart';

import '../core/status.dart';
import '../core/settings.dart';

class UserActivity extends InheritedWidget {
  final VoidCallback changed;
  const UserActivity({super.key, required this.changed, required super.child});
  static void touch(BuildContext context) =>
      context.getInheritedWidgetOfExactType<UserActivity>()?.changed();
  @override
  bool updateShouldNotify(UserActivity oldWidget) =>
      changed != oldWidget.changed;
}

typedef SubmitAction = Future<bool> Function(Map<String, dynamic> values);

class Panel extends StatelessWidget {
  final String title;
  final Widget child;
  final Widget? trailing;
  const Panel({
    super.key,
    required this.title,
    required this.child,
    this.trailing,
  });
  @override
  Widget build(BuildContext context) => Card(
    margin: EdgeInsets.zero,
    child: Padding(
      padding: const EdgeInsets.all(20),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            children: [
              Expanded(
                child: Text(
                  title,
                  style: Theme.of(context).textTheme.titleMedium,
                ),
              ),
              if (trailing != null) trailing!,
            ],
          ),
          const SizedBox(height: 16),
          child,
        ],
      ),
    ),
  );
}

class PanelGrid extends StatelessWidget {
  final List<Widget> children;
  const PanelGrid({super.key, required this.children});
  @override
  Widget build(BuildContext context) => LayoutBuilder(
    builder: (context, box) {
      final columns = box.maxWidth >= 1000
              ? 3
              : box.maxWidth >= 650
              ? 2
              : 1,
          width = (box.maxWidth - (columns - 1) * 16) / columns;
      return Wrap(
        spacing: 16,
        runSpacing: 16,
        children: [
          for (final child in children) SizedBox(width: width, child: child),
        ],
      );
    },
  );
}

class Facts extends StatelessWidget {
  final Map<String, dynamic> values;
  const Facts(this.values, {super.key});
  @override
  Widget build(BuildContext context) => Column(
    children: [
      for (final e in values.entries)
        Padding(
          padding: const EdgeInsets.symmetric(vertical: 6),
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Expanded(
                child: Text(
                  e.key,
                  style: Theme.of(context).textTheme.bodyMedium,
                ),
              ),
              const SizedBox(width: 16),
              Flexible(
                child: SelectableText(
                  e.value?.toString() ?? 'Unavailable',
                  textAlign: TextAlign.end,
                  style: const TextStyle(fontWeight: FontWeight.w600),
                ),
              ),
            ],
          ),
        ),
    ],
  );
}

class InlineFields extends StatefulWidget {
  final String title, button;
  final String? hint;
  final List<dynamic> fields;
  final bool busy, destructive;
  final SubmitAction submit;
  final Future<String> Function(Map<String, dynamic>)? generate;
  const InlineFields({
    super.key,
    required this.title,
    required this.fields,
    required this.submit,
    this.button = 'Save',
    this.hint,
    this.busy = false,
    this.destructive = false,
    this.generate,
  });
  @override
  State<InlineFields> createState() => _InlineFieldsState();
}

Future<List<int>> readBoundedFile(XFile file, int limit) async {
  final bytes = <int>[];
  await for (final chunk in file.openRead()) {
    if (bytes.length + chunk.length > limit) {
      bytes.fillRange(0, bytes.length, 0);
      throw ArgumentError('File exceeds the allowed size');
    }
    bytes.addAll(chunk);
  }
  return bytes;
}

class _InlineFieldsState extends State<InlineFields> {
  final controls = <String, TextEditingController>{},
      values = <String, dynamic>{},
      files = <String, String>{},
      visible = <String>{};
  bool confirmed = false, running = false;
  String error = '';
  @override
  void initState() {
    super.initState();
    for (final f in widget.fields) {
      final key = f['key'] as String;
      controls[key] = TextEditingController(
        text: f['initial']?.toString() ?? '',
      );
      if (f['kind'] == 'bool') values[key] = f['initial'] == true;
    }
  }

  @override
  void didUpdateWidget(covariant InlineFields oldWidget) {
    super.didUpdateWidget(oldWidget);
    final keys = widget.fields.map((f) => f['key'] as String).toSet();
    for (final key in {
      ...controls.keys,
      ...values.keys,
      ...files.keys,
    }.where((k) => !keys.contains(k)).toList()) {
      controls.remove(key)?.dispose();
      values.remove(key);
      files.remove(key);
      visible.remove(key);
    }
    for (final field in widget.fields) {
      final key = field['key'] as String,
          previous = oldWidget.fields.where((f) => f['key'] == key).firstOrNull;
      if (previous == null || previous['kind'] != field['kind']) {
        controls.remove(key)?.dispose();
        values.remove(key);
        files.remove(key);
        visible.remove(key);
        if (field['kind'] == 'bool') {
          values[key] = field['initial'] == true;
        } else if (field['kind'] != 'file') {
          controls[key] = TextEditingController(
            text: field['initial']?.toString() ?? '',
          );
        }
        continue;
      }
      if (field['kind'] == 'bool') {
        if (values[key] == (previous['initial'] == true))
          values[key] = field['initial'] == true;
      } else if (field['kind'] != 'secret' &&
          field['kind'] != 'file' &&
          controls[key]?.text == (previous['initial']?.toString() ?? '')) {
        controls[key]?.text = field['initial']?.toString() ?? '';
      }
    }
  }

  @override
  void dispose() {
    for (final controller in controls.values) {
      controller.clear();
      controller.dispose();
    }
    values.clear();
    super.dispose();
  }

  Future<void> submit() async {
    setState(() {
      running = true;
      error = '';
    });
    try {
      final result = <String, dynamic>{...values};
      for (final f in widget.fields) {
        final key = f['key'] as String, kind = f['kind'];
        if (kind == 'file') {
          if (!result.containsKey(key))
            throw ArgumentError('Choose ${f['label']}');
        } else if (kind != 'bool') {
          final value = controls[key]!.text;
          result[key] = kind == 'int'
              ? int.parse(value)
              : kind == 'list'
              ? value
                    .split(',')
                    .map((v) => v.trim())
                    .where((v) => v.isNotEmpty)
                    .toList()
              : value;
        }
      }
      if (await widget.submit(result) && mounted) {
        for (final f in widget.fields) {
          if (f['kind'] == 'secret' || f['kind'] == 'file') {
            controls[f['key']]?.clear();
            values.remove(f['key']);
            files.remove(f['key']);
          }
        }
        confirmed = false;
      }
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      if (mounted) setState(() => running = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    final enabled = !widget.busy && !running;
    return Panel(
      title: widget.title,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          if (widget.hint != null)
            Padding(
              padding: const EdgeInsets.only(bottom: 12),
              child: Text(widget.hint!),
            ),
          for (final f in widget.fields)
            Padding(
              padding: const EdgeInsets.only(bottom: 12),
              child: field(f, enabled),
            ),
          if (widget.destructive)
            CheckboxListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Confirm this change'),
              value: confirmed,
              onChanged: enabled
                  ? (value) => setState(() => confirmed = value == true)
                  : null,
            ),
          if (error.isNotEmpty)
            Padding(
              padding: const EdgeInsets.only(bottom: 12),
              child: Text(
                error,
                style: TextStyle(color: Theme.of(context).colorScheme.error),
              ),
            ),
          Align(
            alignment: Alignment.centerRight,
            child: FilledButton(
              onPressed: enabled && (!widget.destructive || confirmed)
                  ? submit
                  : null,
              child: Text(running ? 'Working…' : widget.button),
            ),
          ),
        ],
      ),
    );
  }

  Widget field(dynamic f, bool enabled) {
    final key = f['key'] as String, kind = f['kind'];
    if (kind == 'bool')
      return SwitchListTile(
        contentPadding: EdgeInsets.zero,
        title: Text(f['label'] as String),
        value: values[key] == true,
        onChanged: enabled
            ? (value) => setState(() => values[key] = value)
            : null,
      );
    if (kind == 'file')
      return OutlinedButton.icon(
        onPressed: enabled
            ? () async {
                try {
                  final file = await openFile();
                  if (file == null) return;
                  if (await file.length() > (f['max_bytes'] as int? ?? 1048576))
                    throw ArgumentError('File exceeds the allowed size');
                  final data = await readBoundedFile(
                    file,
                    f['max_bytes'] as int? ?? 1048576,
                  );
                  try {
                    if (mounted &&
                        widget.fields.any(
                          (field) =>
                              field['key'] == key && field['kind'] == 'file',
                        ))
                      setState(() {
                        files[key] = file.name;
                        values[key] = base64Encode(data);
                        error = '';
                      });
                  } finally {
                    data.fillRange(0, data.length, 0);
                  }
                } catch (e) {
                  if (mounted) setState(() => error = errorMessage(e));
                }
              }
            : null,
        icon: const Icon(Icons.attach_file),
        label: Text(files[key] ?? f['label'] as String),
      );
    if (f['choices'] is List)
      return DropdownButtonFormField<String>(
        initialValue: controls[key]!.text,
        isExpanded: true,
        decoration: InputDecoration(labelText: f['label'] as String),
        items: [
          for (final value in f['choices'] as List)
            DropdownMenuItem(
              value: value as String,
              child: Text((f['labels'] as Map?)?[value] as String? ?? value),
            ),
        ],
        onChanged: enabled
            ? (value) => setState(() => controls[key]!.text = value ?? '')
            : null,
      );
    return TextField(
      controller: controls[key],
      onChanged: (_) => UserActivity.touch(context),
      enabled: enabled,
      obscureText: kind == 'secret' && !visible.contains(key),
      autocorrect: false,
      enableSuggestions: false,
      maxLines: kind == 'secret' ? 1 : f['lines'] as int? ?? 1,
      keyboardType: kind == 'int' ? TextInputType.number : TextInputType.text,
      decoration: InputDecoration(
        labelText: f['label'] as String,
        suffixIcon: kind == 'secret'
            ? Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  if ((f['generate'] != null || key == 'new_key') &&
                      widget.generate != null)
                    IconButton(
                      tooltip: 'Generate',
                      icon: const Icon(Icons.refresh),
                      onPressed: enabled
                          ? () async {
                              try {
                                final params = <String, dynamic>{'length': 24};
                                if (f['generate'] == 'pin')
                                  params['mode'] = 'pin';
                                if (key == 'new_key')
                                  params.addAll({
                                    'mode': 'key',
                                    'bytes':
                                        {
                                          '3': 24,
                                          '8': 16,
                                          '10': 24,
                                          '12': 32,
                                        }[controls['algorithm']?.text] ??
                                        32,
                                  });
                                final value = await widget.generate!(params);
                                if (mounted) controls[key]?.text = value;
                              } catch (e) {
                                if (mounted)
                                  setState(() => error = errorMessage(e));
                              }
                            }
                          : null,
                    ),
                  IconButton(
                    tooltip: visible.contains(key) ? 'Hide' : 'Show',
                    onPressed: () => setState(() {
                      if (!visible.add(key)) visible.remove(key);
                    }),
                    icon: Icon(
                      visible.contains(key)
                          ? Icons.visibility_off_outlined
                          : Icons.visibility_outlined,
                    ),
                  ),
                ],
              )
            : null,
      ),
    );
  }
}

class GeneratorPanel extends StatefulWidget {
  final Future<String> Function(Map<String, dynamic>) generate;
  final Future<void> Function(String) copy;
  final ClientSettings settings;
  const GeneratorPanel({
    super.key,
    required this.generate,
    required this.copy,
    required this.settings,
  });
  @override
  State<GeneratorPanel> createState() => _GeneratorPanelState();
}

class _GeneratorPanelState extends State<GeneratorPanel> {
  String value = '', error = '';
  bool working = false;
  GeneratorPreferences get preferences => widget.settings.generator;
  String get mode => preferences.mode;
  int get length => preferences.length;
  int get words => preferences.words;
  bool get unambiguous => preferences.unambiguous;
  Map<String, bool> get groups => preferences.groups;
  Future<void> change(VoidCallback update) async {
    setState(() {
      update();
      value = '';
      error = '';
    });
    try {
      await widget.settings.saveGenerator();
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    }
  }

  Future<void> generate() async {
    setState(() {
      working = true;
      error = '';
    });
    try {
      final result = await widget.generate(preferences.toJson());
      if (mounted) setState(() => value = result);
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      if (mounted) setState(() => working = false);
    }
  }

  @override
  Widget build(BuildContext context) => Panel(
    title: 'Password generator',
    child: Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Wrap(
          spacing: 8,
          runSpacing: 8,
          children: [
            for (final item in {
              'password': 'Password',
              'passphrase': 'Passphrase',
            }.entries)
              ChoiceChip(
                label: Text(item.value),
                selected: mode == item.key,
                onSelected: working
                    ? null
                    : (_) {
                        if (mode != item.key)
                          change(() => preferences.mode = item.key);
                      },
              ),
          ],
        ),
        const SizedBox(height: 20),
        Container(
          padding: const EdgeInsets.all(20),
          decoration: BoxDecoration(
            color: Theme.of(context).colorScheme.surfaceContainerHighest,
            borderRadius: BorderRadius.circular(12),
          ),
          child: SelectableText(
            value.isEmpty
                ? 'Generate a ${mode == 'password' ? 'password' : 'passphrase'}'
                : value,
            style: Theme.of(context).textTheme.headlineSmall,
          ),
        ),
        const SizedBox(height: 16),
        Row(
          children: [
            Text(mode == 'password' ? 'Length: $length' : 'Words: $words'),
            Expanded(
              child: Slider(
                value: (mode == 'password' ? length : words).toDouble(),
                min: mode == 'password' ? 8 : 4,
                max: mode == 'password' ? 128 : 12,
                divisions: mode == 'password' ? 120 : 8,
                onChanged: working
                    ? null
                    : (v) {
                        final count = v.round();
                        if (count != (mode == 'password' ? length : words))
                          change(() {
                            if (mode == 'password') {
                              preferences.length = count;
                            } else {
                              preferences.words = count;
                            }
                          });
                      },
              ),
            ),
          ],
        ),
        if (mode == 'password')
          Wrap(
            spacing: 12,
            runSpacing: 8,
            children: [
              for (final group in groups.keys)
                FilterChip(
                  label: Text(
                    {
                      'lower': 'a–z',
                      'upper': 'A–Z',
                      'digits': '0–9',
                      'symbols': '!@#',
                    }[group]!,
                  ),
                  selected: groups[group]!,
                  onSelected: working
                      ? null
                      : (v) => change(() => groups[group] = v),
                ),
              FilterChip(
                label: const Text('Exclude ambiguous'),
                selected: unambiguous,
                onSelected: working
                    ? null
                    : (v) => change(() => preferences.unambiguous = v),
              ),
            ],
          ),
        if (error.isNotEmpty)
          Text(
            error,
            style: TextStyle(color: Theme.of(context).colorScheme.error),
          ),
        const SizedBox(height: 20),
        Wrap(
          spacing: 12,
          runSpacing: 8,
          alignment: WrapAlignment.end,
          children: [
            OutlinedButton.icon(
              onPressed: value.isEmpty ? null : () => widget.copy(value),
              icon: const Icon(Icons.copy),
              label: const Text('Copy'),
            ),
            FilledButton.icon(
              onPressed:
                  working || mode == 'password' && !groups.values.any((v) => v)
                  ? null
                  : generate,
              icon: const Icon(Icons.refresh),
              label: Text(
                working
                    ? 'Generating…'
                    : value.isEmpty
                    ? 'Generate'
                    : 'Regenerate',
              ),
            ),
          ],
        ),
      ],
    ),
  );
}

// SPDX-License-Identifier: GPL-3.0-or-later
import 'package:file_selector/file_selector.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

import '../core/otp_uri.dart';
import '../core/otp_qr.dart';
import '../core/status.dart';
import 'widgets.dart';

class OtpFields extends StatefulWidget {
  final String title, button;
  final String? hint;
  final List<dynamic> fields;
  final bool busy, totpOnly;
  final Map<String, dynamic>? imported;
  final SubmitAction submit;
  const OtpFields({
    super.key,
    required this.title,
    required this.fields,
    required this.button,
    required this.submit,
    this.hint,
    this.busy = false,
    this.totpOnly = false,
    this.imported,
  });
  @override
  State<OtpFields> createState() => _OtpFieldsState();
}

class _OtpFieldsState extends State<OtpFields> {
  final uri = TextEditingController();
  Map<String, dynamic> values = {};
  int generation = 0;
  bool reading = false, submitting = false;
  String error = '';
  @override
  void initState() {
    super.initState();
    values = {...?widget.imported};
    widget.imported?.clear();
  }

  @override
  void dispose() {
    uri.clear();
    uri.dispose();
    values.clear();
    super.dispose();
  }

  Future<void> importSetup(
    Future<Map<String, dynamic>?> Function() load,
  ) async {
    if (reading || submitting || widget.busy) return;
    setState(() {
      reading = true;
      error = '';
    });
    try {
      final result = await load();
      if (result == null) return;
      if (!mounted || widget.busy) {
        result.clear();
        return;
      }
      setState(() {
        values.clear();
        values = result;
        generation++;
        uri.clear();
      });
    } catch (e) {
      if (mounted) setState(() => error = errorMessage(e));
    } finally {
      if (mounted) setState(() => reading = false);
    }
  }

  Future<void> chooseImage() => importSetup(() async {
    final file = await openFile();
    if (file == null) return null;
    final data = await readBoundedFile(file, otpImageLimit),
        bytes = Uint8List.fromList(data);
    data.fillRange(0, data.length, 0);
    try {
      return await decodeOtpImage(bytes, totpOnly: widget.totpOnly);
    } finally {
      bytes.fillRange(0, bytes.length, 0);
    }
  });
  @override
  Widget build(BuildContext context) {
    final enabled = !widget.busy && !reading && !submitting;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        TextField(
          controller: uri,
          enabled: enabled,
          obscureText: true,
          autocorrect: false,
          enableSuggestions: false,
          onChanged: (_) => UserActivity.touch(context),
          decoration: const InputDecoration(
            labelText: 'OTP setup URI (otpauth://)',
          ),
        ),
        Wrap(
          spacing: 8,
          runSpacing: 4,
          children: [
            TextButton.icon(
              onPressed: enabled
                  ? () => importSetup(
                      () async =>
                          parseOtpUri(uri.text, totpOnly: widget.totpOnly),
                    )
                  : null,
              icon: const Icon(Icons.link),
              label: const Text('Import URI'),
            ),
            TextButton.icon(
              onPressed: enabled
                  ? () => importSetup(
                      () async => parseOtpUri(
                        (await Clipboard.getData(Clipboard.kTextPlain))?.text ??
                            '',
                        totpOnly: widget.totpOnly,
                      ),
                    )
                  : null,
              icon: const Icon(Icons.paste),
              label: const Text('Paste OTP URI'),
            ),
            TextButton.icon(
              onPressed: enabled ? chooseImage : null,
              icon: const Icon(Icons.qr_code),
              label: const Text('Import QR image'),
            ),
          ],
        ),
        if (error.isNotEmpty)
          Text(
            error,
            style: TextStyle(color: Theme.of(context).colorScheme.error),
          ),
        InlineFields(
          key: ValueKey(generation),
          title: widget.title,
          hint: widget.hint,
          busy: !enabled,
          button: widget.button,
          fields: [
            for (final f in widget.fields)
              {
                ...Map<String, dynamic>.from(f as Map),
                if (values.containsKey(f['key'])) 'initial': values[f['key']],
              },
          ],
          submit: (params) async {
            if (!enabled) return false;
            setState(() => submitting = true);
            try {
              final result = await widget.submit(params);
              if (result && mounted)
                setState(() {
                  values.clear();
                  uri.clear();
                });
              return result;
            } finally {
              if (mounted) setState(() => submitting = false);
            }
          },
        ),
      ],
    );
  }
}

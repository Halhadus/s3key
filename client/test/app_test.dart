// SPDX-License-Identifier: GPL-3.0-or-later
import 'dart:convert';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:s3key_client/ui/widgets.dart';
void main() {
  TestWidgetsFlutterBinding.ensureInitialized();
  test('Management actions have unique labels and field names', () async {
    final catalog = jsonDecode(await rootBundle.loadString('assets/actions.json')) as Map;
    for (final group in catalog.values) {
      final rows = group as List;
      expect(rows.map((r) => r['title']).toSet().length, rows.length);
      for (final row in rows) { final fields = row['fields'] as List; expect(fields.map((f) => f['key']).toSet().length, fields.length); expect((row['method'] as String).split('.').length, 2); }
    }
  });
  testWidgets('Inline validation keeps entered values and stays on the page', (tester) async { await tester.pumpWidget(MaterialApp(home: Scaffold(body: InlineFields(title: 'Example', fields: const [{'key': 'name', 'label': 'Name', 'initial': ''}], submit: (_) async => throw ArgumentError('Choose a name'))))); await tester.enterText(find.byType(TextField), 'kept value'); await tester.tap(find.text('Save')); await tester.pumpAndSettle(); expect(find.text('kept value'), findsOneWidget); expect(find.text('Choose a name'), findsOneWidget); expect(find.byType(AlertDialog), findsNothing); });

}

// Small, defensive parsers for Realtime Database values.
// RTDB hands back loosely typed data (int vs double, missing keys, Map<Object?,Object?>),
// so every model reads through these helpers instead of casting directly.

Map<String, dynamic> asMap(Object? value) {
  if (value is Map) {
    return value.map((k, v) => MapEntry(k.toString(), v));
  }
  return <String, dynamic>{};
}

bool asBool(Object? value, {bool fallback = false}) {
  if (value is bool) return value;
  if (value is num) return value != 0;
  if (value is String) {
    final s = value.toLowerCase();
    if (s == 'true' || s == '1' || s == 'on') return true;
    if (s == 'false' || s == '0' || s == 'off') return false;
  }
  return fallback;
}

double? asDouble(Object? value) {
  if (value is num) return value.toDouble();
  if (value is String) return double.tryParse(value);
  return null;
}

int? asInt(Object? value) {
  if (value is num) return value.round();
  if (value is String) return int.tryParse(value);
  return null;
}

String? asString(Object? value) => value?.toString();

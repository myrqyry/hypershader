const assert = require('node:assert/strict');
const fs = require('node:fs');
const dock = fs.readFileSync('src/ui/shader_builder_dock.cpp','utf8');
const cmake = fs.readFileSync('CMakeLists.txt','utf8');
assert.match(cmake,/HYPERSHADER_NATIVE_GRAPH/);
assert.match(dock,/createNativeGraphPanel/);
assert.match(dock,/addTab\(.*"Graph"\)/);
assert.doesNotMatch(dock,/m_tabs->setCurrentIndex\(m_tabs->count\(\) - 1\)/);
console.log('PASS: native Graph tab with explicit Builder selection');

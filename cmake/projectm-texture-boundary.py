"""Patch only the pinned projectM 4.1.8 texture-admission boundary.

This renderer ships texture-free presets and procedural/feedback textures.
Exclude SOIL2 (including its Apache ETC1 and uncertain PVRTC code) and
upstream embedded artwork. Reject external texture requests instead of
performing filesystem scans or silently showing a missing texture. The
original archive, LGPL notice and this reproducible source change remain
part of the corresponding-source record.
"""
import sys
from pathlib import Path

root = Path(sys.argv[1])
texture = root / "src/libprojectM/Renderer/TextureManager.cpp"
marker = "// hypershader: texture-free projectM boundary"
def validate_boundary():
    body = texture.read_text()
    for path in ("vendor/CMakeLists.txt", "src/libprojectM/CMakeLists.txt",
                 "src/libprojectM/Renderer/CMakeLists.txt"):
        if "SOIL2" in (root / path).read_text():
            raise SystemExit("Partially applied projectM texture boundary")
    if any(token in body for token in ("SOIL2", "SOIL_", "IdleTextures.hpp")):
        raise SystemExit("Texture decoder/artwork still referenced")
    expected = (
        'throw std::runtime_error("External Milkdrop texture is not supported: " + name);',
        'throw std::runtime_error("External Milkdrop texture loading is disabled");',
        'throw std::runtime_error("External random Milkdrop textures are not supported");',
        'm_textures["idlem"] = m_placeholderTexture;',
        'm_textures["idleheadphones"] = m_placeholderTexture;',
    )
    if any(body.count(token) != 1 for token in expected):
        raise SystemExit("Incomplete projectM texture admission boundary")

if "External Milkdrop texture loading is disabled" in texture.read_text():
    # ExternalProject can rerun a patch step after reconfiguration.
    # Validate the actual semantic boundary independently of comments.
    validate_boundary()
    sys.exit(0)

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f"Unexpected projectM source: {old!r}")
    return text.replace(old, new, 1)

def replace_section(text, start, end, replacement):
    if text.count(start) != 1 or text.count(end) != 1:
        raise SystemExit("Unexpected projectM texture function boundary")
    i, j = text.index(start), text.index(end)
    if j <= i:
        raise SystemExit("Invalid projectM source ordering")
    return text[:i] + replacement + text[j:]

files = {}
for rel, lines in {
    "vendor/CMakeLists.txt": ["add_subdirectory(SOIL2)\n"],
    "src/libprojectM/CMakeLists.txt": ["        SOIL2\n", "        $<TARGET_OBJECTS:SOIL2>\n"],
    "src/libprojectM/Renderer/CMakeLists.txt": ["        SOIL2\n", "        IdleTextures.hpp\n"],
}.items():
    f = root / rel
    s = f.read_text()
    for line in lines:
        s = replace_once(s, line, "")
    files[f] = s

s = texture.read_text()
s = replace_once(s, '#include "IdleTextures.hpp"\n', "")
s = replace_once(s, '#include <SOIL2/SOIL2.h>\n', '#include <stdexcept>\n' + marker + "\n")
s = replace_section(s, "    int width{};\n    int height{};\n\n    unsigned int tex = SOIL_load_OGL_texture_from_memory(",
                    "    // Noise textures", """    // The upstream idle artwork is not part of the hypershader payload.
    const unsigned char black[4] = {0, 0, 0, 0};
    glBindTexture(GL_TEXTURE_2D, m_placeholderTexture->TextureID());
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, black);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_textures["idlem"] = m_placeholderTexture;
    m_textures["idleheadphones"] = m_placeholderTexture;

""")
s = replace_section(s, "auto TextureManager::TryLoadingTexture(", "void TextureManager::AddTextureFile(",
"""auto TextureManager::TryLoadingTexture(const std::string& name) -> TextureSamplerDescriptor
{
    throw std::runtime_error("External Milkdrop texture is not supported: " + name);
}

auto TextureManager::LoadTexture(const ScannedFile&) -> std::shared_ptr<Texture>
{
    throw std::runtime_error("External Milkdrop texture loading is disabled");
}

auto TextureManager::GetRandomTexture(const std::string&) -> TextureSamplerDescriptor
{
    throw std::runtime_error("External random Milkdrop textures are not supported");
}

""")
files[texture] = s
for file, content in files.items():
    file.write_text(content)

validate_boundary()

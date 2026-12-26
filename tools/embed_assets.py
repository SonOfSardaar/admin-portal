import gzip
from pathlib import Path


def embed_assets(source, output, assets):
    content = '#pragma once\n#include "admin_portal_core.h"\n'
    for name, filename, content_type in assets:
        compressed = gzip.compress((source / filename).read_bytes(), mtime=0)
        values = ", ".join(f"0x{byte:02x}" for byte in compressed)
        content += f"static const uint8_t {name}Data[] PROGMEM = {{{values}}};\n"
        content += (
            f"static const admin_portal::PortalAsset {name} = "
            f'{{{name}Data, sizeof({name}Data), "{content_type}"}};\n'
        )
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != content:
        output.write_text(content, encoding="utf-8")


def embed_portal_assets(library, build):
    embed_assets(library / "web", build / "portal_assets.h", [
        ("kPortalIndex", "index.html", "text/html; charset=utf-8"),
        ("kPortalCss", "portal.css", "text/css; charset=utf-8"),
        ("kPortalJs", "portal.js", "application/javascript; charset=utf-8"),
        ("kAdminPage", "admin.html", "text/html; charset=utf-8"),
        ("kAdminScript", "admin.js", "application/javascript; charset=utf-8"),
        ("kNetworksPage", "networks.html", "text/html; charset=utf-8"),
        ("kNetworksScript", "networks.js", "application/javascript; charset=utf-8"),
        ("kFirmwarePage", "firmware.html", "text/html; charset=utf-8"),
        ("kFirmwareScript", "firmware.js", "application/javascript; charset=utf-8"),
    ])

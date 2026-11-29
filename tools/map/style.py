# SPDX-License-Identifier: GPL-3.0-or-later
"""A Mapnik style for cycling on a small, dense and dark screen: 330 pixels to
the inch, 256 pixel tiles, so everything is wider and larger than on a desktop."""

PALETTES = {
    # Black is off on an AMOLED screen; what matters is bright enough for the sun
    "dark": dict(
        land="#000000", forest="#0d2b14", green="#0a1d0e", water="#14456e", motorway="#d2603a", major="#e8a33d",
        secondary="#cfc37a", tertiary="#b0b0b0", minor="#7d7d7d", service="#4e4e4e", track="#9a7136", path="#6f6f6f",
        cycle="#35c9ff", rail="#70486f", text="#ffffff", halo="#000000", watertext="#7db9ea", casing="#000000"),
    "light": dict(
        land="#ffffff", forest="#b9dfb3", green="#d7efd0", water="#8fc3ee", motorway="#c0392b", major="#d17a00",
        secondary="#b89b00", tertiary="#6a6a6a", minor="#969696", service="#c4c4c4", track="#8a5a1a", path="#9a9a9a",
        cycle="#0064d2", rail="#8e6a8d", text="#000000", halo="#ffffff", watertext="#0b4f8a", casing="#ffffff"),
}

# Mapnik's scale denominators of Web Mercator zooms, between the zooms
def denominator(zoom):
    return 559082264.028 / 2 ** zoom


def scales(low, high):
    """For the zooms low to high, both included"""
    return (f"<MaxScaleDenominator>{denominator(low - 0.5):.0f}</MaxScaleDenominator>"
            f"<MinScaleDenominator>{denominator(high + 0.5):.0f}</MinScaleDenominator>")


CYCLE = ("[highway] = 'cycleway' or ([bicycle] = 'designated' and "
         "([highway] = 'path' or [highway] = 'footway' or [highway] = 'track'))")

# class: filter, colour, first zoom, width at zooms 12 to 16
ROADS = [
    ("path", "([highway] = 'path' or [highway] = 'footway' or [highway] = 'bridleway' or [highway] = 'steps' "
             f"or [highway] = 'pedestrian') and not ([footway] = 'sidewalk' or [footway] = 'crossing') "
             f"and not ({CYCLE})", "path", 15, [0, 0, 0, 1.4, 2.2], "5,4"),
    ("service", "[highway] = 'service' and not ([service] = 'parking_aisle' or [service] = 'driveway')", "service", 15,
     [0, 0, 0, 1.4, 2.6], None),
    ("track", f"[highway] = 'track' and not ({CYCLE})", "track", 14, [0, 0, 1.4, 2, 3], "8,4"),
    ("minor", "[highway] = 'unclassified' or [highway] = 'residential' or [highway] = 'living_street' "
              "or [highway] = 'road'", "minor", 13, [0, 1, 1.8, 3, 5], None),
    ("tertiary", "[highway] = 'tertiary' or [highway] = 'tertiary_link'", "tertiary", 12, [1.4, 2, 3, 4.5, 6.5], None),
    ("secondary", "[highway] = 'secondary' or [highway] = 'secondary_link'", "secondary", 12, [2, 2.6, 3.8, 5.5, 7.5],
     None),
    ("major", "[highway] = 'primary' or [highway] = 'primary_link' or [highway] = 'trunk' or [highway] = 'trunk_link'",
     "major", 12, [2.4, 3.2, 4.4, 6, 8.5], None),
    ("motorway", "[highway] = 'motorway' or [highway] = 'motorway_link'", "motorway", 12, [2.6, 3.4, 4.6, 6.5, 9],
     None),
    ("cycle", CYCLE, "cycle", 13, [0, 1.6, 2.2, 3, 4], None),
]


def xml(gpkg, palette):
    c = PALETTES[palette]
    styles, layers = [], []

    def layer(name, sql, style):
        styles.append(f'<Style name="{name}">{style}</Style>')
        layers.append(f'<Layer name="{name}" srs="epsg:4326"><StyleName>{name}</StyleName>'
                      f'<Datasource><Parameter name="type">ogr</Parameter><Parameter name="file">{gpkg}</Parameter>'
                      f'<Parameter name="layer_by_sql">{sql}</Parameter></Datasource></Layer>')

    def rule(zooms, what, symbol):
        what = what.replace("<", "&lt;")
        return f"<Rule>{scales(*zooms)}<Filter>{what}</Filter>{symbol}</Rule>"

    areas = "SELECT * FROM multipolygons"
    layer("green", f"{areas} WHERE leisure IN ('park','golf_course','nature_reserve') OR landuse IN ('meadow','grass')",
          f'<Rule>{scales(13, 20)}<PolygonSymbolizer fill="{c["green"]}"/></Rule>')
    layer("forest", f"{areas} WHERE landuse = 'forest' OR natural = 'wood'",
          f'<Rule><PolygonSymbolizer fill="{c["forest"]}"/></Rule>')
    layer("water", f"{areas} WHERE natural = 'water' OR landuse IN ('reservoir','basin') OR waterway = 'riverbank'",
          f'<Rule><PolygonSymbolizer fill="{c["water"]}"/></Rule>')
    layer("waterways", "SELECT * FROM lines WHERE waterway IN ('river','canal','stream')",
          rule((12, 20), "[waterway] != 'stream'", f'<LineSymbolizer stroke="{c["water"]}" stroke-width="2.5"/>')
          + rule((14, 20), "[waterway] = 'stream'", f'<LineSymbolizer stroke="{c["water"]}" stroke-width="1.4"/>'))
    layer("rail", "SELECT * FROM lines WHERE railway IN ('rail','light_rail','narrow_gauge') AND service IS NULL",
          rule((12, 20), "true", f'<LineSymbolizer stroke="{c["rail"]}" stroke-width="1.6"/>'))

    road_sql = "SELECT * FROM lines WHERE highway IS NOT NULL ORDER BY z_order"
    # A gap in the colour of the ground around a road, so that crossings read
    casing = fill = ""
    for name, what, colour, first, widths, dash in ROADS:
        for zoom in range(first, 17):
            high = 20 if zoom == 16 else zoom
            width = widths[zoom - 12]
            dashes = f' stroke-dasharray="{dash}"' if dash else ' stroke-linecap="round" stroke-linejoin="round"'
            if not dash and width > 2.5:
                casing += rule((zoom, high), what,
                               f'<LineSymbolizer stroke="{c["casing"]}" stroke-width="{width + 2}"/>')
            opacity = ' stroke-opacity="0.45"' if name != "cycle" else ""
            fill += rule((zoom, high), f"({what}) and [tunnel] = 'yes'",
                         f'<LineSymbolizer stroke="{c[colour]}" stroke-width="{width}"{opacity}{dashes}/>')
            fill += rule((zoom, high), f"({what}) and not ([tunnel] = 'yes')",
                         f'<LineSymbolizer stroke="{c[colour]}" stroke-width="{width}"{dashes}/>')
    layer("casing", road_sql, casing)
    layer("roads", road_sql, fill)

    def label(size, colour, extra=""):
        return (f'<TextSymbolizer face-name="Noto Sans Bold" size="{size}" fill="{c[colour]}" '
                f'halo-fill="{c["halo"]}" halo-radius="2" avoid-edges="true" {extra}>[name]</TextSymbolizer>')

    along = 'placement="line" spacing="300" minimum-distance="40" max-char-angle-delta="25"'
    point = 'placement="point" wrap-width="120" minimum-distance="10"'
    named = "SELECT * FROM points WHERE name IS NOT NULL AND place IN "
    layer("towns", f"{named}('city','town')",
          rule((12, 13), "true", label(22, "text", point)) + rule((14, 20), "true", label(26, "text", point)))
    layer("villages", f"{named}('village','suburb')",
          rule((12, 13), "true", label(16, "text", point)) + rule((14, 20), "true", label(20, "text", point)))
    layer("hamlets", f"{named}('hamlet','neighbourhood','quarter','isolated_dwelling')",
          rule((14, 20), "true", label(15, "text", point)))
    layer("lakes", f"{areas} WHERE name IS NOT NULL AND natural = 'water' "
          "AND amenity IS NULL AND (water IS NULL OR water NOT IN ('fountain','pool','reflecting_pool','river'))",
          rule((14, 20), "[mapnik::geometry_type] = polygon", label(15, "watertext", point)))
    layer("streets", "SELECT * FROM lines WHERE highway IS NOT NULL AND name IS NOT NULL ORDER BY z_order DESC",
          rule((14, 14), "[z_order] >= 6", label(13, "text", along))
          + rule((15, 15), "[z_order] >= 5", label(14, "text", along))
          + rule((16, 20), "[z_order] >= 4", label(15, "text", along)))
    return (f'<Map srs="epsg:3857" background-color="{c["land"]}" buffer-size="160">'
            + "".join(styles) + "".join(layers) + "</Map>")

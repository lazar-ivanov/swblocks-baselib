#
# This file is part of the swblocks-baselib library.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

"""
Unit tests for scripts/impersonation/builtin_profiles.py, which stores curl-impersonate's data and derives the
library's built-in browser profiles from it (notes/plans/issues/l7-e-builtin-profiles-design.md, 9's Q7).

The first three hold the committed files to the script: the header is byte for byte its output from the stored
sources, each stored file is the one PROVENANCE records, and each profile cites what is stored. The rest exercise the
script's rules on inputs of their own, each where a refresh would meet it - most of them a source the script must
refuse rather than guess at. The last group holds the browser files beside utf_baselib_h2profiles5's vectors to the
script as the first holds the header, and exercises what they carry (notes/plans/issues/l7-h-vectors-and-refresh-design.md,
3.3).
"""

import copy
import hashlib
import re
import shutil
import sys
from pathlib import Path

import pytest

REPOSITORY = Path(__file__).resolve().parents[2]
TOOL = REPOSITORY / "scripts" / "impersonation" / "builtin_profiles.py"

sys.path.insert(0, str(TOOL.parent))

import builtin_profiles as bp  # noqa: E402


# ---------------------------------------------------------------------------------------------------------------------
# The committed files
# ---------------------------------------------------------------------------------------------------------------------

def test_the_header_is_the_scripts_output():
    # A checkout which converts line ends (the Windows section's L7-E Q3) converts this file too: compare what is
    # committed, whose lines end LF
    assert bp.HEADER.read_bytes().replace(b"\r\n", b"\n") == bp.header_text(bp.DATA).encode("ascii"), \
        "BuiltinProfileDocuments.h was edited by hand, or the script or its sources changed: run its generate command"


def test_check_takes_a_converted_copy_and_refuses_an_altered_one(tmp_path, capsys):
    # from what generate writes, whose lines end LF, so that the case holds on a checkout which converted HEADER
    header = bp.header_text(bp.DATA).encode("ascii")
    converted, altered = tmp_path / "converted.h", tmp_path / "altered.h"
    converted.write_bytes(header.replace(b"\n", b"\r\n"))
    altered.write_bytes(header.replace(b'"weight": 255', b'"weight": 254', 1))
    assert bp.main(["check", "--header", str(bp.HEADER)]) == 0
    assert bp.main(["check", "--header", str(converted)]) == 0
    assert bp.main(["check", "--header", str(altered)]) == 1
    assert "is not what generate writes" in capsys.readouterr().out


def test_each_stored_file_is_the_one_provenance_records():
    provenance = bp.read_provenance(bp.DATA)
    names = [name for name, _, _ in provenance["files"]]
    for name, _, digest in provenance["files"]:
        assert hashlib.sha256((bp.DATA / name).read_bytes()).hexdigest() == digest, name
    assert sorted(path.name for path in bp.DATA.iterdir()) == sorted(names + [bp.PROVENANCE, "README.md"])
    assert provenance["release"] == "v2.4.2" and provenance["commit"].startswith("71b5a036")
    assert [name for name, _, _ in provenance["original-files"]] == [bp.ORIGINAL_LICENCE]
    assert (bp.DATA / bp.ORIGINAL_LICENCE).read_text().startswith("MIT License\n\nCopyright (c) 2022 lwthiker\n")


def test_the_readme_names_provenances_release_and_commits():
    """The story beside the files: it must not outlive a refresh, so it names the release and both commits in full,
    and no other full commit."""
    provenance = bp.read_provenance(bp.DATA)
    readme = (bp.DATA / "README.md").read_text()
    commits = (provenance["commit"], provenance["original-commit"])
    assert provenance["release"] in readme and all(commit in readme for commit in commits)
    assert set(re.findall(r"\b[0-9a-f]{40}\b", readme)) == set(commits)


def test_each_profile_cites_what_is_stored():
    documents, provenance = bp.derive_documents(bp.DATA)
    stored = dict((name, path) for name, path, _ in provenance["files"])
    for family, (_, _, document) in zip(bp.FAMILIES, documents):
        source = family.get("recording") or bp.FAMILIES[0]["recording"]
        target = family.get("target") or bp.FAMILIES[0]["target"]
        (first, last), _ = provenance["parts"][target]
        assert document["deviations"][0] == "source: lexiforest/curl-impersonate v2.4.2 71b5a036 %s %s:%d-%d" % (
            stored[source], bp.PATCH, first, last)


# ---------------------------------------------------------------------------------------------------------------------
# The TLS layer
# ---------------------------------------------------------------------------------------------------------------------

def hello(**changes):
    """A hello as read_hello leaves it, with what derive_tls needs and nothing else."""
    result = {
        "grease": False,
        "permutes": False,
        "suites": [0x1301, 0xc02b],
        "extensions": {
            "supported_groups": {"supported_groups": [0x001d, 0x0017]},
            "keyshare": {"key_shares": [{"group": 0x001d}]},
            "signature_algorithms": {"sig_hash_algs": [0x0403, 0x0804]},
            "supported_versions": {"supported_versions": ["TLS_VERSION_1_3", "TLS_VERSION_1_2"]},
            "application_layer_protocol_negotiation": {"alpn_list": ["h2", "http/1.1"]},
            "ec_point_formats": {"ec_point_formats": [0, 1, 2]},
        },
    }
    result.update(changes)
    return result


def test_a_plain_hello_derives_with_only_the_order_listed():
    tls, deviations = bp.derive_tls(hello(), "Browser", "test")
    assert tls["cipherSuitesTls13"] == ["TLS_AES_128_GCM_SHA256"]
    assert tls["cipherSuitesTls12"] == ["TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"]
    assert tls["groups"] == [{"name": "x25519", "keyShare": True}, {"name": "secp256r1", "keyShare": False}]
    assert tls["signatureAlgorithms"] == ["ecdsa_secp256r1_sha256", "rsa_pss_rsae_sha256"]
    assert not tls["sessionTicket"] and not tls["padding"]
    assert deviations == ["tls: the extensions go out in OpenSSL's fixed order, not the recording's"]


def test_grease_is_dropped_wherever_it_is_and_listed_once():
    sample = hello(grease=False)
    sample["extensions"]["supported_groups"]["supported_groups"].insert(0, bp.GREASE)
    sample["extensions"]["keyshare"]["key_shares"].insert(0, {"group": bp.GREASE})
    sample["extensions"]["supported_versions"]["supported_versions"].insert(0, bp.GREASE)
    tls, deviations = bp.derive_tls(sample, "Browser", "test")
    assert [group["name"] for group in tls["groups"]] == ["x25519", "secp256r1"]
    assert deviations.count("tls: no GREASE value is sent") == 1


def test_a_repeat_is_named_once_and_listed():
    sample = hello()
    sample["extensions"]["signature_algorithms"]["sig_hash_algs"] = [0x0403, 0x0805, 0x0805]
    tls, deviations = bp.derive_tls(sample, "Browser", "test")
    assert tls["signatureAlgorithms"] == ["ecdsa_secp256r1_sha256", "rsa_pss_rsae_sha384"]
    assert "tls: rsa_pss_rsae_sha384, which the recording lists twice, is named once" in deviations


def test_a_compiled_out_suite_is_left_out_only_beside_its_deviation():
    tls, deviations = bp.derive_tls(hello(suites=[0x1301, 0xc02b, 0x000a]), "Browser", "test")
    assert "TLS_RSA_WITH_3DES_EDE_CBC_SHA" not in tls["cipherSuitesTls12"]
    assert "tls: TLS_RSA_WITH_3DES_EDE_CBC_SHA is left out: the linked OpenSSL compiles it out" in deviations
    _, deviations = bp.derive_tls(hello(suites=[0x1301, 0xc02b, 0xc012, 0x000a]), "Browser", "test")
    assert ("tls: TLS_ECDHE_RSA_WITH_3DES_EDE_CBC_SHA and TLS_RSA_WITH_3DES_EDE_CBC_SHA are left out: the linked "
            "OpenSSL compiles them out") in deviations


def test_sha1_is_named_and_listed_as_not_sent():
    sample = hello()
    sample["extensions"]["signature_algorithms"]["sig_hash_algs"] = [0x0403, 0x0203, 0x0201]
    tls, deviations = bp.derive_tls(sample, "Browser", "test")
    assert tls["signatureAlgorithms"] == ["ecdsa_secp256r1_sha256", "ecdsa_sha1", "rsa_pkcs1_sha1"]
    assert "tls: ecdsa_sha1 and rsa_pkcs1_sha1 are named but not sent: security level 2 keeps SHA-1 out" in deviations


def test_an_extension_this_library_cannot_send_is_listed():
    sample = hello(permutes=True)
    sample["extensions"]["compress_certificate"] = {"algorithms": [2]}
    sample["extensions"]["ec_point_formats"] = {"ec_point_formats": [0]}
    _, deviations = bp.derive_tls(sample, "Browser", "test")
    assert deviations == [
        "tls: compress_certificate (27) is not sent: the linked OpenSSL is built without a certificate compressor",
        "tls: the extensions go out in OpenSSL's fixed order, where Browser permutes them",
        "tls: ec_point_formats offers 0, 1 and 2, where the recording offers 0",
    ]


@pytest.mark.parametrize("change", [
    lambda sample: sample["extensions"]["supported_groups"]["supported_groups"].append(0x001e),
    lambda sample: sample["extensions"]["signature_algorithms"]["sig_hash_algs"].append(0x0807),
    lambda sample: sample["extensions"]["keyshare"]["key_shares"].append({"group": 0x0018}),
    lambda sample: sample["extensions"]["supported_versions"]["supported_versions"].append("TLS_VERSION_1_1"),
    lambda sample: sample["extensions"].pop("keyshare"),
])
def test_what_the_script_does_not_know_stops_it(change):
    sample = hello()
    change(sample)
    with pytest.raises(bp.ProfileError):
        bp.derive_tls(sample, "Browser", "test")


@pytest.mark.parametrize("suites, extensions", [
    ([0x1301, 0x0005], [{"type": "server_name"}]),
    ([0x1301, 0x1301], [{"type": "server_name"}]),
    ([0x1301], [{"type": "pre_shared_key"}]),
    ([0x1301], [{"type": "token_binding"}]),
    ([0x1301], [{"type": "server_name"}, {"type": "server_name"}]),
])
def test_a_hello_the_script_cannot_take_stops_it(suites, extensions):
    with pytest.raises(bp.ProfileError):
        bp.read_hello({"ciphersuites": suites, "extensions": extensions}, "test")


# ---------------------------------------------------------------------------------------------------------------------
# The HTTP/2 layer
# ---------------------------------------------------------------------------------------------------------------------

def frames(*extra, **headers):
    stream = headers.get("stream", 1)
    result = [
        {"frame_type": "SETTINGS", "settings": [{"key": 1, "value": 65536}], "stream_id": 0},
        {"frame_type": "WINDOW_UPDATE", "stream_id": 0, "window_size_increment": 15663105},
    ]
    result += list(extra)
    result.append({"frame_type": "HEADERS", "headers": ["accept: */*"],
                   "pseudo_headers": [":method", ":authority", ":scheme", ":path"], "stream_id": stream})
    return {"frames": result}


def family(**changes):
    """A family as derive_http2 needs it, of which nothing is known."""
    result = {"sensitive": "IndexAsAnyOther", "pseudo": "IndexAsAnyOther", "hpack": None, "liveness": "CountingPing",
              "engine": None}
    result.update(changes)
    return result


def test_the_table_weight_is_the_octet_on_the_wire():
    recorded = bp.read_http2(frames(), "test")
    http2, deviations = bp.derive_http2(recorded, {"http2_stream_weight": 256, "http2_stream_exclusive": 1,
                                                   "split_cookies": True}, "test", family())
    assert http2["headersPriority"] == {"isSet": True, "streamDependency": 0, "weight": 255, "exclusive": True}
    assert http2["cookieCrumbling"] is True
    assert deviations[0] == "http2: headersPriority's streamDependency 0 is derived; the target table names none"
    http2, _ = bp.derive_http2(recorded, {"http2_no_priority": True}, "test", family())
    assert http2["headersPriority"] == {"isSet": False} and http2["cookieCrumbling"] is False


def test_the_fields_kept_out_of_the_hpack_tables_are_the_familys():
    recorded = bp.read_http2(frames(), "test")
    entry = {"http2_no_priority": True}
    http2, deviations = bp.derive_http2(recorded, entry, "test", family())
    assert http2["hpackSensitiveFields"] == "IndexAsAnyOther" and http2["hpackPseudoHeaders"] == "IndexAsAnyOther"
    assert any(text.endswith("HPACK representation is not sourced") for text in deviations)
    http2, deviations = bp.derive_http2(recorded, entry, "test", family(
        sensitive="NeverIndexShortCookies", pseudo="PathIsLiteral", hpack="a file"))
    assert http2["hpackSensitiveFields"] == "NeverIndexShortCookies" and http2["hpackPseudoHeaders"] == "PathIsLiteral"
    assert any(text.endswith("hpackSensitiveFields and hpackPseudoHeaders are sourced, from a file")
               for text in deviations)
    documents = {item["family"]: (item["sensitive"], item["pseudo"]) for item in bp.FAMILIES if "sensitive" in item}
    assert documents == {"chrome": ("IndexAsAnyOther", "OnlyAuthority"),
                         "firefox": ("NeverIndexShortCookies", "PathIsLiteral"),
                         "safari": ("IndexAsAnyOther", "IndexAsAnyOther")}


def test_the_check_of_a_silent_connection_is_the_familys():
    recorded = bp.read_http2(frames(), "test")
    entry = {"http2_no_priority": True}
    for liveness, is_listed in (("CountingPing", False), ("ZeroPing", False), ("NoPing", True)):
        http2, deviations = bp.derive_http2(recorded, entry, "test", family(liveness=liveness))
        assert http2["livenessCheck"] == liveness
        assert any("given up without a PING" in text for text in deviations) == is_listed
    documents = {item["family"]: item["liveness"] for item in bp.FAMILIES if "liveness" in item}
    assert documents == {"chrome": "CountingPing", "firefox": "ZeroPing", "safari": "NoPing"}


def test_a_later_stream_and_an_early_empty_settings_are_listed():
    recorded = bp.read_http2(frames({"frame_type": "SETTINGS", "settings": [], "stream_id": 0}, stream=15), "test")
    _, deviations = bp.derive_http2(recorded, {"http2_no_priority": True}, "test", family())
    assert deviations[0] == ("http2: the first request goes on stream 1; the recording's is on stream 15, which the "
                             "source cannot show was the connection's first")
    _, known = bp.derive_http2(recorded, {"http2_no_priority": True}, "test", family(engine="gecko"))
    assert known[0] == ("http2: the first request goes on stream 1; the recording's is on stream 15, and the browser "
                        "opens stream 3 first")
    assert deviations[1].startswith("http2: the recording sends an empty SETTINGS before its first HEADERS")


@pytest.mark.parametrize("recorded, entry", [
    (frames({"frame_type": "PRIORITY", "stream_id": 3}), {"http2_no_priority": True}),
    (frames(), {}),
    (frames(), {"http2_stream_weight": 257}),
    (frames(), {"http2_no_priority": True, "http2_streams": "3:0:0:201"}),
])
def test_an_opening_the_script_does_not_read_stops_it(recorded, entry):
    with pytest.raises(bp.ProfileError):
        bp.derive_http2(bp.read_http2(recorded, "test"), entry, "test", family())


def test_a_setting_above_the_loaders_ceiling_stops_the_script():
    recorded = bp.read_http2(frames(), "test")
    recorded["settings"] = [(6, 262145)]
    with pytest.raises(bp.ProfileError):
        bp.derive_http2(recorded, {"http2_no_priority": True}, "test", family())


# ---------------------------------------------------------------------------------------------------------------------
# The target table and the version strings
# ---------------------------------------------------------------------------------------------------------------------

def test_an_entry_reads_as_its_fields():
    lines = [
        "+  {",
        '+    .target = "browser1",',
        "+    .ssl_version = CURL_SSLVERSION_TLSv1_2 | CURL_SSLVERSION_MAX_DEFAULT,",
        '+    .ciphers =',
        '+      "A:"',
        '+      "B",  /* two pieces */',
        "+    .http_headers = {",
        '+      "Accept: \\"quoted\\"",',
        '+      "Te: trailers"',
        "+    },",
        "+    .http2_stream_weight = 256,  // the RFC's weight",
        "+    .split_cookies = true,",
        "+    .tls_extension_order = NULL,",
        "+  },",
    ]
    assert bp.read_entry(lines, "test") == {
        "target": "browser1",
        "ssl_version": "CURL_SSLVERSION_TLSv1_2 | CURL_SSLVERSION_MAX_DEFAULT",
        "ciphers": "A:B",
        "http_headers": ['Accept: "quoted"', "Te: trailers"],
        "http2_stream_weight": 256,
        "split_cookies": True,
        "tls_extension_order": None,
    }


@pytest.mark.parametrize("lines", [
    ["  {", "  },"],
    ["+  {", '+    .target = "a\\n",', "+  },"],
    ["+  {", '+    .target = "a",', '+    .target = "b",', "+  },"],
    ["+  {", "+    .weight = 1 + 2,", "+  },"],
])
def test_an_entry_the_script_cannot_read_stops_it(lines):
    with pytest.raises(bp.ProfileError):
        bp.read_entry(lines, "test")


def test_the_brands_compose_back_as_recorded():
    text = '"Not;A=Brand";v="8", "Chromium";v="150", "Google Chrome";v="150"'
    brands = bp.parse_brands(text, "test")
    assert brands[0] == {"brand": "Not;A=Brand", "version": "8"}
    assert bp.compose_brands(brands) == text
    for bad in ('"Chromium";v=150', '"Chromium";v="150",', '"Chromium";v="150","Google Chrome"'):
        with pytest.raises(bp.ProfileError):
            bp.parse_brands(bad, "test")


def test_chromiums_ladder_must_begin_with_the_recordings_own_steps():
    chrome = bp.read_recording(bp.DATA / bp.FAMILIES[0]["recording"])
    entry = {"http_headers": [bp.capitalised(name) + ": " + value
                              for name, value in chrome["http2"]["headers"]["fields"]]}
    headers, _, _ = bp.derive_headers(chrome["http2"], entry, bp.FAMILIES[0], "test")
    assert headers["acceptLanguageQValues"] == bp.CHROMIUM_LADDER
    changed = copy.deepcopy(chrome["http2"])
    fields = changed["headers"]["fields"]
    index = [name for name, _ in fields].index("accept-language")
    fields[index] = ("accept-language", "en-US,en;q=0.8")
    with pytest.raises(bp.ProfileError):
        bp.derive_headers(changed, entry, bp.FAMILIES[0], "test")


def recorded_as(family_):
    """A family's recording, and an entry of the target table which fits it."""
    recording = bp.read_recording(bp.DATA / family_["recording"])
    return recording["http2"], {"http_headers": [bp.capitalised(name) + ": " + value
                                                 for name, value in recording["http2"]["headers"]["fields"]]}


@pytest.mark.parametrize("family_", [item for item in bp.FAMILIES if item.get("engine")],
                         ids=lambda item: item["family"])
def test_an_engines_page_load_is_the_recordings_with_marks(family_):
    """The order which the browser's source gives is held to the one which was recorded."""
    recorded, entry = recorded_as(family_)
    headers, _, _ = bp.derive_headers(recorded, entry, family_, "test")
    items = [item for item in headers["navigation"]["defaultHeaders"] if "place" not in item]
    assert [item["name"] for item in items if item["name"] not in ("host", "connection")] == [
        name for name, _ in recorded["headers"]["fields"]]
    changed = copy.deepcopy(recorded)
    fields = changed["headers"]["fields"]
    fields[-1], fields[-2] = fields[-2], fields[-1]
    entry["http_headers"][-1], entry["http_headers"][-2] = entry["http_headers"][-2], entry["http_headers"][-1]
    with pytest.raises(bp.ProfileError, match="not in the order of"):
        bp.derive_headers(changed, entry, family_, "test")
    with pytest.raises(bp.ProfileError):
        del fields[0], entry["http_headers"][0]
        bp.derive_headers(changed, entry, family_, "test")


def test_the_marks_of_an_engine_are_spelled_and_safari_has_none():
    for item in (item for item in bp.FAMILIES if "recording" in item):
        recorded, entry = recorded_as(item)
        headers, _, _ = bp.derive_headers(recorded, entry, item, "test")
        for name in ("navigation", "fetch", "subresource"):
            kind = headers[name]
            marks = [header["name"] for header in kind["defaultHeaders"] if "place" in header]
            assert bool(marks) == (item["engine"] is not None)
            assert set(marks) <= set(kind["http1CaseMap"])
            assert all(kind["http1CaseMap"][mark] == bp.capitalised(mark) for mark in marks)
            assert "origin" in kind["http1CaseMap"] or not marks


def test_a_ladder_is_the_recorded_q_values():
    assert bp.ladder_of("en-US,en;q=0.9", "test") == ["0.9"]
    assert bp.ladder_of("en-US,en;q=0.7,fr;q=0.3", "test") == ["0.7", "0.3"]
    for bad in ("en-US", "en-US;q=0.9,en", "en-US,en;q=1"):
        with pytest.raises(bp.ProfileError):
            bp.ladder_of(bad, "test")


# ---------------------------------------------------------------------------------------------------------------------
# Edge
# ---------------------------------------------------------------------------------------------------------------------

def edge_pair():
    return (bp.read_recording(bp.DATA / bp.EDGE["evidence"][0]), bp.read_recording(bp.DATA / bp.EDGE["evidence"][1]))


def test_the_evidence_pair_differs_only_as_edge_says():
    edge, chrome = edge_pair()
    assert bp.edge_differences(edge, chrome, "test") == [
        ("accept", "Edge 120's recording differs from Chrome 120's in it, without image/avif")]


@pytest.mark.parametrize("field", ["sec-fetch-mode", "sec-ch-ua", "user-agent"])
def test_another_difference_in_the_pair_stops_the_script(field):
    edge, chrome = edge_pair()
    edge = copy.deepcopy(edge)
    fields = edge["http2"]["headers"]["fields"]
    index = [name for name, _ in fields].index(field)
    fields[index] = (field, fields[index][1] + "x")
    with pytest.raises(bp.ProfileError):
        bp.edge_differences(edge, chrome, "test")


def change_status_request(edge):
    edge["hello"]["extensions"]["status_request"]["status_request_type"] = 2


def change_stream(edge):
    edge["http2"]["headers"]["stream"] = 3


def change_permutes(edge):
    edge["permutes"] = not edge["permutes"]


def change_window(edge):
    edge["http2"]["window"] += 1


@pytest.mark.parametrize("change", [change_status_request, change_stream, change_permutes, change_window])
def test_a_difference_in_the_pairs_opening_or_hello_stops_the_script(change):
    edge, chrome = edge_pair()
    edge = copy.deepcopy(edge)
    change(edge)
    with pytest.raises(bp.ProfileError):
        bp.edge_differences(edge, chrome, "test")


def test_where_the_pairs_empty_settings_falls_is_not_weighed():
    """Only Chrome 120's recording has an empty SETTINGS before its HEADERS: the capture's timing, so EDGE names it."""
    edge, chrome = edge_pair()
    assert chrome["http2"]["emptySettingsFirst"] and not edge["http2"]["emptySettingsFirst"]
    assert "emptySettingsFirst" in bp.EDGE["unweighed_frames"]
    assert [name for name, _ in bp.edge_differences(edge, chrome, "test")] == ["accept"]


# ---------------------------------------------------------------------------------------------------------------------
# The import
# ---------------------------------------------------------------------------------------------------------------------

COMMIT = "71b5a036cb3dfa390a6625fc74685dae226908b8"
ORIGINAL_COMMIT = "822dbefe42e077fb9f3f16eaf0eca24944e5aadc"


def import_into(tmp_path, data, **clone_changes):
    """An import of the fake clone, with the original project's licence as stored."""
    return bp.import_release(clone(tmp_path, **clone_changes), "v2.4.2", data, bp.DATA / bp.ORIGINAL_LICENCE,
                             ORIGINAL_COMMIT)


def clone(tmp_path, head=COMMIT, tag=COMMIT):
    """A clone as the import reads one: .git's files, the cited recordings and licence as stored, and a patch which
    holds the stored excerpt's parts among lines of its own."""
    root = tmp_path / "clone"
    (root / ".git").mkdir(parents=True)
    (root / ".git" / "HEAD").write_text(head + "\n")
    (root / ".git" / "packed-refs").write_text(
        "# pack-refs with: peeled fully-peeled sorted\n%s refs/tags/v2.4.2\n" % tag)
    (root / "tests" / "signatures").mkdir(parents=True)
    provenance = bp.read_provenance(bp.DATA)
    for name, path, _ in provenance["files"]:
        if name not in (bp.EXCERPT, bp.ORIGINAL_LICENCE):
            shutil.copyfile(str(bp.DATA / name), str(root / path))
    excerpt = bp.lines_of((bp.DATA / bp.EXCERPT).read_bytes())
    patch = []
    for label, (_, (first, last)) in sorted(provenance["parts"].items(), key=lambda item: item[1][1]):
        patch += [b"+filler before %s\n" % label.encode("ascii")] * 3 + excerpt[first - 1:last]
    (root / "patches").mkdir()
    (root / "patches" / "curl.patch").write_bytes(b"".join(patch + [b"+the end\n"]))
    return root


def test_the_import_stores_the_cited_files_and_their_provenance(tmp_path):
    data = tmp_path / "data"
    import_into(tmp_path, data)
    for name in [name for name, _, _ in bp.read_provenance(bp.DATA)["files"]]:
        assert (data / name).read_bytes() == (bp.DATA / name).read_bytes(), name
    provenance = bp.read_provenance(data)
    assert provenance["commit"] == COMMIT and provenance["release"] == "v2.4.2"
    assert provenance["original"] == bp.ORIGINAL and provenance["original-commit"] == ORIGINAL_COMMIT
    assert provenance["parts"]["chrome150"] == ((4, 86), (1, 83))
    assert [label for label in provenance["parts"]] == ["chrome150", "firefox144", "safari2601", bp.STRUCT]

    # The same header, but for the citations: they name the entries' lines in this clone's patch
    expected = bp.header_text(bp.DATA)
    stored = bp.read_provenance(bp.DATA)["parts"]
    for label, ((first, last), _) in provenance["parts"].items():
        expected = expected.replace("%s:%d-%d\"" % (bp.PATCH, stored[label][0][0], stored[label][0][1]),
                                    "%s:%d-%d\"" % (bp.PATCH, first, last))
    assert bp.header_text(data) == expected
    assert expected != bp.header_text(bp.DATA)


@pytest.mark.parametrize("head, tag", [
    (COMMIT, "0" * 40),
    ("ref: refs/heads/main", COMMIT),
])
def test_the_import_refuses_a_clone_which_is_not_the_release(tmp_path, head, tag):
    with pytest.raises(bp.ProfileError):
        import_into(tmp_path, tmp_path / "data", head=head, tag=tag)


def test_the_import_removes_only_what_an_earlier_import_stored(tmp_path):
    data = tmp_path / "data"
    data.mkdir()
    (data / "old.yaml").write_text("old")
    (data / "kept.txt").write_text("not the import's")
    (data / bp.PROVENANCE).write_text("file: old.yaml tests/signatures/old.yaml %s\n" % ("0" * 64))
    import_into(tmp_path, data)
    assert not (data / "old.yaml").exists()
    assert (data / "kept.txt").read_text() == "not the import's"


def test_a_later_import_carries_the_original_licence_over(tmp_path):
    data = tmp_path / "data"
    import_into(tmp_path, data)
    bp.import_release(clone(tmp_path / "again"), "v2.4.2", data)
    provenance = bp.read_provenance(data)
    assert provenance["original-commit"] == ORIGINAL_COMMIT
    assert (data / bp.ORIGINAL_LICENCE).read_bytes() == (bp.DATA / bp.ORIGINAL_LICENCE).read_bytes()


@pytest.mark.parametrize("commit", [None, "822dbefe"])
def test_an_import_with_no_original_licence_to_take_stops(tmp_path, commit):
    with pytest.raises(bp.ProfileError):
        if commit is None:
            bp.import_release(clone(tmp_path), "v2.4.2", tmp_path / "data")
        else:
            bp.import_release(clone(tmp_path), "v2.4.2", tmp_path / "data", bp.DATA / bp.ORIGINAL_LICENCE, commit)


@pytest.mark.parametrize("what", ["file", "directory"])
def test_the_import_reads_nothing_outside_the_clone(tmp_path, what):
    root = clone(tmp_path)
    outside = tmp_path / "outside"
    outside.mkdir()
    recording = root / bp.RECORDINGS / bp.FAMILIES[0]["recording"]
    target = outside / recording.name
    shutil.copyfile(str(recording), str(target))
    try:
        if what == "file":
            recording.unlink()
            recording.symlink_to(target)
        else:
            shutil.move(str(root / bp.RECORDINGS), str(outside / "signatures"))
            (outside / "signatures" / recording.name).write_bytes(target.read_bytes())
            (root / bp.RECORDINGS).symlink_to(outside / "signatures", target_is_directory=True)
    except (OSError, NotImplementedError) as error:
        pytest.skip("this platform makes no symbolic link here: %s" % error)
    with pytest.raises(bp.ProfileError, match="is not a regular file inside the clone"):
        bp.import_release(root, "v2.4.2", tmp_path / "data", bp.DATA / bp.ORIGINAL_LICENCE, ORIGINAL_COMMIT)
    assert not (tmp_path / "data").exists()


# ---------------------------------------------------------------------------------------------------------------------
# The browser files beside utf_baselib_h2profiles5's vectors
# ---------------------------------------------------------------------------------------------------------------------

def sections_of(text):
    """A browser file's sections by name, as the vector cases read them: a comment, then a blank line before each
    "[name]" line and its values."""
    top, _, rest = text.partition("\n\n[")
    assert all(line.startswith("#") for line in top.split("\n")), "the comment holds a line which is not one"
    sections = {}
    for block in ("[" + rest).rstrip("\n").split("\n\n"):
        lines = block.split("\n")
        assert lines[0].startswith("[") and lines[0].endswith("]") and lines[0][1:-1] not in sections, lines[0]
        sections[lines[0][1:-1]] = lines[1:]
    return sections


def chrome_hello():
    """Chrome 150's hello as its recording holds it, which read_codes( ) is given."""
    with open(str(bp.DATA / bp.FAMILIES[0]["recording"]), "rb") as stream:
        return bp.yaml.safe_load(stream)["signature"]["tls_client_hello"]


def test_the_browser_files_are_the_scripts_output():
    expected = bp.browser_files(bp.DATA)
    assert sorted(path.name for path in bp.BROWSER_FILES.glob("browser-*")) == sorted(name for name, _ in expected)
    for name, text in expected:
        # what is committed, whose lines end LF, as the header's case compares it
        assert (bp.BROWSER_FILES / name).read_bytes().replace(b"\r\n", b"\n") == text.encode("ascii"), \
            "%s was edited by hand, or the script or its sources changed: run its generate command" % name


def test_generate_writes_the_header_and_the_browser_files(tmp_path):
    # the path a refresh's step 5 runs: the browser files' directory made, and every file derived before any is written
    header, files = tmp_path / "h", tmp_path / "b" / "new"
    assert bp.main(["generate", "--header", str(header), "--browser-files", str(files)]) == 0
    assert header.read_bytes() == bp.header_text(bp.DATA).encode("ascii")
    expected = bp.browser_files(bp.DATA)
    assert sorted(path.name for path in files.iterdir()) == sorted(name for name, _ in expected)
    for name, text in expected:
        assert (files / name).read_bytes() == text.encode("ascii"), name


def test_check_takes_converted_browser_files_and_refuses_an_altered_one(tmp_path, capsys):
    for name, text in bp.browser_files(bp.DATA):
        (tmp_path / name).write_bytes(text.replace("\n", "\r\n").encode("ascii"))
    assert bp.main(["check", "--browser-files", str(tmp_path)]) == 0
    altered = tmp_path / "browser-safari.txt"
    altered.write_bytes(altered.read_bytes().replace(b"\r\n0x0805\r\n", b"\r\n0x0806\r\n", 1))
    capsys.readouterr()
    assert bp.main(["check", "--browser-files", str(tmp_path)]) == 1
    assert "browser-safari.txt is not what generate writes" in capsys.readouterr().out


def test_every_extension_the_script_knows_has_one_code_point_of_its_own():
    assert set(bp.EXTENSION_CODES) == set(bp.EXTENSIONS)
    assert len(set(bp.EXTENSION_CODES.values())) == len(bp.EXTENSION_CODES)


def test_a_browser_file_carries_the_hello_as_sent():
    files = dict(bp.browser_files(bp.DATA))
    chrome = sections_of(files["browser-chrome.txt"])
    # GREASE wherever Chrome's recording has it: first among the suites, first and last among the extensions, and
    # first in each list which carries it
    assert chrome["hello.cipher-suites"][0] == "0x0a0a"
    assert chrome["hello.extensions"][0] == chrome["hello.extensions"][-1] == "0x0a0a"
    assert chrome["hello.supported-groups"][0] == chrome["hello.key-share-groups"][0] == "0x0a0a"
    assert chrome["hello.supported-versions"] == ["0x0a0a", "0x0304", "0x0303"]
    assert chrome["hello.alpn-protocols"] == ["h2", "http/1.1"]
    assert chrome["permutes-extensions"] == ["true"]
    assert [name for name in chrome if name.startswith("stated.")] == []
    # a repeat stays where it is, since the browser's JA4 hashes the algorithms as sent
    assert sections_of(files["browser-safari.txt"])["hello.signature-algorithms"][4:6] == ["0x0805", "0x0805"]
    # Edge's is Chrome 150's recording, and its comment says so
    edge, base = files["browser-edge.txt"].partition("\n\n["), files["browser-chrome.txt"].partition("\n\n[")
    assert edge[2] == base[2] and "standing in for Edge's own" in edge[0]


def test_a_browser_file_states_what_its_recording_states():
    firefox = sections_of(dict(bp.browser_files(bp.DATA))["browser-firefox.txt"])
    assert firefox["recording"] == [bp.FAMILIES[2]["recording"]] and firefox["permutes-extensions"] == ["false"]
    assert [name for name in firefox if name.startswith("stated.")] == [name for _, name in bp.STATED]
    assert firefox["stated.ja3-hash"] == ["6f7889b9fb1a62a9577e685c1fcfa919"]
    assert firefox["stated.akamai"] == ["1:65536;2:0;4:131072;5:16384|12517377|0|m,p,a,s"]


@pytest.mark.parametrize("third_party, message", [
    ({"ja3_text": "771,4865,0,29,0", "ja3_hash": "0" * 32}, "ja3_hash is not the MD5 of ja3_text"),
    ({"ja3n_text": "771,4865,0,29,0"}, "ja3n_text without ja3n_hash"),
    ({"ja4": "t13d0000h2_000000000000_000000000000"}, "which this script does not read"),
    ({"akamai_text": "", "akamai_hash": "0" * 32}, "akamai_text is not a printable string"),
])
def test_a_statement_the_script_cannot_hold_to_itself_stops_it(third_party, message):
    with pytest.raises(bp.ProfileError, match=message):
        bp.read_stated(third_party, "test")


def unknown_extension(hello):
    hello["extensions"].append({"type": "an_extension_of_tomorrow"})


def unknown_version(hello):
    hello["handshake_version"] = "TLS_VERSION_9_9"


def oversized_suite(hello):
    hello["ciphersuites"].append(0x10000)


def unnamed_share(hello):
    next(extension for extension in hello["extensions"] if extension["type"] == "keyshare")["key_shares"].append({})


@pytest.mark.parametrize("change, message", [
    (unknown_extension, "EXTENSION_CODES does not name"),
    (unknown_version, "handshake_version"),
    (oversized_suite, "is not a code point"),
    (unnamed_share, "a key share"),
])
def test_a_hello_the_browser_files_cannot_carry_stops_the_script(change, message):
    sample = chrome_hello()
    assert bp.read_codes(copy.deepcopy(sample), "test")["extensions"][0] == bp.GREASE_CODE
    change(sample)
    with pytest.raises(bp.ProfileError, match=message):
        bp.read_codes(sample, "test")


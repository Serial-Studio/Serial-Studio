"""
Spec 0133 -- built-in dataset filters over the API.

AC1: a filter set over the API survives project.exportJson -> project.loadJson, and a project
without a filter exports neither key.
AC10: the catalog, the schema, set and get; an unknown filter, an unknown parameter and an
out-of-range parameter are all refused.
AC9 (integration half): without an entitlement, setting a filter fails with OPERATION_FAILED
and removing one still works.

Also pins that a filter reaches a value that stands still when change-driven transforms skip
its dataset, and that a filter starts over after a text value (R8 as amended 2026-12-23), each
on a frame lane and in a project only dashboard.tick refreshes.

The filter math itself is pinned by the C++ units tst_dataset_filters and tst_filter_bank.

Requires the app running with the API server on (localhost:7777).

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import copy
import time

import pytest

from utils import APIError

_PARSER = """
function parse(frame) {
  return frame.split(",");
}
"""

_TARGET = {"groupId": 0, "datasetId": 0}


def _project() -> dict:
    datasets = [
        {"title": "Weight", "value": "%1", "index": 1, "graph": True},
        {"title": "Speed", "value": "%2", "index": 2, "graph": True},
    ]

    return {
        "title": "Dataset filters",
        "frameEnd": "\\n",
        "frameDetection": 0,
        "decoder": 0,
        "sources": [
            {
                "sourceId": 0,
                "title": "Device A",
                "busType": 0,
                "frameStart": "",
                "frameEnd": "\\n",
                "frameDetection": 0,
                "checksumAlgorithm": "",
                "decoderMethod": 0,
                "frameParserCode": _PARSER,
                "frameParserLanguage": 0,
                "connectionSettings": {},
            }
        ],
        "groups": [{"title": "G", "widget": "", "datasets": datasets}],
        "actions": [],
    }


def _exported_datasets(api_client) -> dict:
    config = api_client.command("project.exportJson")["config"]
    return {d["title"]: d for d in config["groups"][0]["datasets"]}


def _entitled(api_client) -> bool:
    """True with an activated license or a running trial."""
    if not api_client.command_exists("licensing.getStatus"):
        return False

    if api_client.command("licensing.getStatus").get("isActivated", False):
        return True

    return api_client.command("licensing.getTrialStatus").get("trialEnabled", False)


def _catalog(api_client) -> list:
    return api_client.command("project.dataset.listFilters")["filters"]


def _require_filters(api_client) -> None:
    if not _catalog(api_client):
        pytest.skip("this build carries no dataset filters")

    if not _entitled(api_client):
        pytest.skip("setting a filter needs a license or an active trial")


@pytest.mark.project
def test_the_catalog_lists_every_filter_with_a_schema(api_client, clean_state):
    """AC10: every catalog entry has a schema whose defaults build the filter."""
    filters = _catalog(api_client)
    if not filters:
        pytest.skip("this build carries no dataset filters")

    assert len(filters) == 17
    assert {f["family"] for f in filters} == {
        "smoothing",
        "frequency",
        "estimation",
        "control",
    }

    for entry in filters:
        schema = api_client.command(
            "project.dataset.getFilterSchema", {"filter": entry["id"]}
        )
        assert schema["id"] == entry["id"]
        assert schema["params"], f"{entry['id']} has no parameters"
        for param in schema["params"]:
            assert param["type"] in ("int", "float"), f"{entry['id']}.{param['key']}"
            assert "default" in param, f"{entry['id']}.{param['key']}"

    with pytest.raises(APIError) as refused:
        api_client.command("project.dataset.getFilterSchema", {"filter": "no_such"})

    assert refused.value.code == "INVALID_PARAM"


@pytest.mark.project
def test_set_get_and_round_trip(api_client, clean_state):
    """AC1 + AC10: set fills the defaults, get returns them, export -> load keeps them."""
    _require_filters(api_client)
    api_client.load_project_from_json(_project())

    empty = api_client.command("project.dataset.getFilter", _TARGET)
    assert empty["filter"] == ""
    assert empty["filterParams"] == {}

    result = api_client.command(
        "project.dataset.setFilter",
        {**_TARGET, "filter": "low_pass", "filterParams": {"cutoff": 5}},
    )
    assert result["updated"]
    assert result["filterParams"] == {"cutoff": 5, "order": 2}

    stored = api_client.command("project.dataset.getFilter", _TARGET)
    assert stored["filter"] == "low_pass"
    assert stored["filterParams"] == {"cutoff": 5, "order": 2}

    first = _exported_datasets(api_client)
    assert first["Weight"]["filter"] == "low_pass"
    assert first["Weight"]["filterParams"] == {"cutoff": 5, "order": 2}
    assert "filter" not in first["Speed"]
    assert "filterParams" not in first["Speed"]

    config = api_client.command("project.exportJson")["config"]
    api_client.load_project_from_json(copy.deepcopy(config))
    assert _exported_datasets(api_client) == first


@pytest.mark.project
def test_a_project_without_filters_exports_neither_key(api_client, clean_state):
    """AC1: a project that uses no filter writes none of the new keys."""
    api_client.load_project_from_json(_project())
    for title, dataset in _exported_datasets(api_client).items():
        assert "filter" not in dataset, f"{title} gained filter"
        assert "filterParams" not in dataset, f"{title} gained filterParams"
        assert "filterSlot" not in dataset, f"{title} gained the runtime slot"


@pytest.mark.project
def test_removing_a_filter_clears_both_keys(api_client, clean_state):
    """AC1: an empty filter id removes the filter and its parameters."""
    _require_filters(api_client)
    api_client.load_project_from_json(_project())
    api_client.command(
        "project.dataset.setFilter", {**_TARGET, "filter": "median", "filterParams": {}}
    )
    assert _exported_datasets(api_client)["Weight"]["filter"] == "median"

    api_client.command("project.dataset.setFilter", {**_TARGET, "filter": ""})
    weight = _exported_datasets(api_client)["Weight"]
    assert "filter" not in weight
    assert "filterParams" not in weight


@pytest.mark.project
@pytest.mark.parametrize(
    "filter_id, params",
    [
        ("no_such_filter", {}),
        ("low_pass", {"bogus": 1}),
        ("low_pass", {"cutoff": "fast"}),
        ("low_pass", {"order": 99}),
        ("median", {"window": 4}),
        ("band_pass", {"lowCutoff": 50, "highCutoff": 5}),
    ],
)
def test_set_refuses_what_the_filter_cannot_run(
    api_client, clean_state, filter_id, params
):
    """AC10: an unknown filter, an unknown or non-numeric parameter, an out-of-range value and
    a combination the filter rejects are refused, and the dataset is left as it was."""
    _require_filters(api_client)
    api_client.load_project_from_json(_project())

    with pytest.raises(APIError) as refused:
        api_client.command(
            "project.dataset.setFilter",
            {**_TARGET, "filter": filter_id, "filterParams": params},
        )

    assert refused.value.code == "INVALID_PARAM"
    assert refused.value.message
    assert api_client.command("project.dataset.getFilter", _TARGET)["filter"] == ""


@pytest.mark.project
def test_setting_a_filter_needs_an_entitlement(api_client, clean_state):
    """AC9: without a license or a trial, set fails with OPERATION_FAILED; clearing works."""
    if not _catalog(api_client):
        pytest.skip("this build carries no dataset filters")

    if _entitled(api_client):
        pytest.skip("the session holds a license or an active trial")

    api_client.load_project_from_json(_project())
    with pytest.raises(APIError) as refused:
        api_client.command(
            "project.dataset.setFilter", {**_TARGET, "filter": "low_pass"}
        )

    assert refused.value.code == "OPERATION_FAILED"
    assert api_client.command("project.dataset.getFilter", _TARGET)["filter"] == ""

    cleared = api_client.command("project.dataset.setFilter", {**_TARGET, "filter": ""})
    assert cleared["updated"]


# ---------------------------------------------------------------------------
# A filtered computed dataset and one that reads it. "0,<microamps>" writes the loop, "1,<n>"
# writes a variable neither dataset reads, so most frames skip both transforms. A negative
# loop value is a lost sensor: the transform returns a text.
# ---------------------------------------------------------------------------

_LOOP_PARSER = """
function parse(frame) {
  var p = frame.split(",");
  tableSet("T", p[0] === "0" ? "raw" : "other", parseFloat(p[1]));
  return %s;
}
"""

_LOOP_TRANSFORM = """
function transform(value) {
  var raw = tableGet("T", "raw") || 0;
  return raw < 0 ? "Disconnected" : raw / 1000;
}
"""

_READER_TRANSFORM = """
function transform(value) {
  var loop = datasetGetFinal("LOOP");
  tableSet("T", "seen", loop);
  return loop;
}
"""


def _loop_project(parsed: str, time_constant: float = 0.15) -> dict:
    project = _project()
    project["changeDrivenTransforms"] = True
    project["sources"][0]["busType"] = 1
    project["sources"][0]["frameEnd"] = "\n"
    project["sources"][0]["frameParserCode"] = _LOOP_PARSER % parsed
    project["tables"] = [
        {
            "name": "T",
            "registers": [
                {"name": name, "type": "computed", "value": 0}
                for name in ("raw", "other", "seen")
            ],
        }
    ]
    common = {"virtual": True, "transformLanguage": 0}
    project["groups"][0]["datasets"] = [
        {
            **common,
            "title": "Loop",
            "index": 1,
            "uniqueId": 10,
            "alias": "LOOP",
            "transformCode": _LOOP_TRANSFORM,
            "filter": "exponential",
            "filterParams": {"timeConstant": time_constant},
        },
        {
            **common,
            "title": "Reader",
            "index": 2,
            "uniqueId": 11,
            "transformCode": _READER_TRANSFORM,
        },
    ]
    return project


def _run_loop(api_client, device_simulator, microamps: int, seconds: float) -> None:
    """One loop sample, then frames that leave it unchanged, with the refresh a control
    script makes."""
    device_simulator.send_frame(f"0,{microamps}\n".encode())
    end = time.monotonic() + seconds
    count = 0
    while time.monotonic() < end:
        count += 1
        device_simulator.send_frame(f"1,{count}\n".encode())
        if count % 4 == 0:
            api_client.command("dashboard.tick")

        time.sleep(0.01)


def _open_loop(api_client, device_simulator, project: dict) -> None:
    """Loads the project and connects it to the simulated device."""
    api_client.load_project_from_json(project)
    time.sleep(0.3)
    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    api_client.set_operation_mode("project")
    api_client.command("project.activate")
    time.sleep(0.2)
    api_client.connect_device()
    assert device_simulator.wait_for_connection(timeout=5.0)


def _seen(api_client) -> float:
    """What the dataset that reads the filtered loop saw last."""
    params = {"table": "T", "name": "seen"}
    return float(api_client.command("project.dataTable.getValue", params)["value"])


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.parametrize("parsed", ["[]", "[0]"], ids=["tick-only", "frame-lane"])
def test_a_filter_settles_on_a_value_that_stands_still(
    api_client, clean_state, device_simulator, parsed
):
    """A loop that drops to zero and stays there reads zero, in the dataset that reads the
    filtered one too; it used to freeze partway, at a believable value."""
    _require_filters(api_client)
    _open_loop(api_client, device_simulator, _loop_project(parsed))

    _run_loop(api_client, device_simulator, 12000, 3.0)
    assert _seen(api_client) == pytest.approx(12.0, abs=0.05)

    _run_loop(api_client, device_simulator, 0, 3.0)
    assert _seen(api_client) == pytest.approx(0.0, abs=0.05)


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.parametrize("parsed", ["[]", "[0]"], ids=["tick-only", "frame-lane"])
def test_a_filter_starts_over_after_a_text_value(
    api_client, clean_state, device_simulator, parsed
):
    """A loop that is lost at 12 mA and comes back at 4 mA reads 4 mA at once. With a time
    constant of five seconds a filter that kept its memory would still read above 10 mA a
    second after the return."""
    _require_filters(api_client)
    _open_loop(api_client, device_simulator, _loop_project(parsed, time_constant=5.0))

    _run_loop(api_client, device_simulator, 12000, 2.0)
    assert _seen(api_client) == pytest.approx(12.0, abs=0.05)

    _run_loop(api_client, device_simulator, -1, 0.5)
    _run_loop(api_client, device_simulator, 4000, 1.0)
    assert _seen(api_client) == pytest.approx(4.0, abs=0.05)

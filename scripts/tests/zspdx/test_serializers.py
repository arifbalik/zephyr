#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
#
# SPDX-License-Identifier: Apache-2.0
"""Tests for what the zspdx serializers emit for a module dependency component."""

import pytest
from conftest import DEPS_DOCUMENT
from spdx_tools.spdx.validation.document_validator import validate_full_spdx_document
from zspdx.model import ExternalReference, ExternalReferenceType

CPE = "cpe:2.3:a:vendor:product:1.2.3:*:*:*:*:*:*:*"
PURL = "pkg:github/vendor/product@1.2.3"


class TestExternalReference:
    """Tests for locator classification in the format-agnostic model."""

    @pytest.mark.parametrize(
        ("locator", "expected"),
        [
            pytest.param(CPE, ExternalReferenceType.CPE23, id="cpe"),
            pytest.param(PURL, ExternalReferenceType.PURL, id="purl"),
            pytest.param("https://example.com/product", ExternalReferenceType.OTHER, id="other"),
        ],
    )
    def test_from_locator(self, locator, expected):
        assert ExternalReference.from_locator(locator).reference_type is expected

    def test_empty_locator_rejected(self):
        with pytest.raises(ValueError):
            ExternalReference.from_locator("")


@pytest.fixture
def graph(make_graph, module_component):
    """A graph with one component carrying external references, and one without."""
    return make_graph(
        module_component("mymodule-deps", [CPE, PURL]),
        module_component("other-deps"),
    )


class TestSPDX2Serialization:
    """Tests for the SPDX 2.x tag-value output."""

    def test_document_is_valid(self, graph, spdx2_documents):
        _, documents = spdx2_documents(graph)
        assert validate_full_spdx_document(documents[DEPS_DOCUMENT]) == []

    def test_every_component_becomes_a_package(self, graph, spdx2_documents):
        """A component keeps its own name, whether or not it carries a CPE."""
        _, documents = spdx2_documents(graph)
        assert {p.name for p in documents[DEPS_DOCUMENT].packages} == {
            "mymodule-deps",
            "other-deps",
        }

    def test_external_references(self, graph, spdx2_documents):
        _, documents = spdx2_documents(graph)
        package = next(p for p in documents[DEPS_DOCUMENT].packages if p.name == "mymodule-deps")
        emitted = {
            (str(r.category.name), r.reference_type, r.locator) for r in package.external_references
        }
        assert emitted == {("SECURITY", "cpe23Type", CPE), ("PACKAGE_MANAGER", "purl", PURL)}

    def test_component_without_references(self, graph, spdx2_documents):
        _, documents = spdx2_documents(graph)
        package = next(p for p in documents[DEPS_DOCUMENT].packages if p.name == "other-deps")
        assert package.external_references == []


class TestSPDX3Serialization:
    """Tests for the SPDX 3.x JSON-LD output, at every supported version."""

    def test_every_component_becomes_a_package(self, graph, spdx3_documents):
        spdx, documents = spdx3_documents(graph)
        packages = [
            o for o in documents[DEPS_DOCUMENT].objects if isinstance(o, spdx.software_Package)
        ]
        assert sorted(p.name for p in packages) == ["mymodule-deps", "other-deps"]

    def test_external_identifiers(self, graph, spdx3_documents):
        spdx, documents = spdx3_documents(graph)
        package = next(
            o
            for o in documents[DEPS_DOCUMENT].objects
            if isinstance(o, spdx.software_Package) and o.name == "mymodule-deps"
        )
        emitted = {(i.externalIdentifierType, i.identifier) for i in package.externalIdentifier}
        assert emitted == {
            (spdx.ExternalIdentifierType.cpe23, CPE),
            (spdx.ExternalIdentifierType.packageUrl, PURL),
        }

    def test_component_without_references(self, graph, spdx3_documents):
        spdx, documents = spdx3_documents(graph)
        package = next(
            o
            for o in documents[DEPS_DOCUMENT].objects
            if isinstance(o, spdx.software_Package) and o.name == "other-deps"
        )
        assert package.externalIdentifier == []

    def test_license_expression_no_id_collision(self, make_graph, module_component, spdx3_documents):
        expr_a = "(Apache-2.0 OR MIT) AND BSD-3-Clause"
        expr_b = "Apache-2.0 OR (MIT AND BSD-3-Clause)"
        comp_a = module_component("comp-a")
        comp_a.concluded_license = expr_a
        comp_b = module_component("comp-b")
        comp_b.concluded_license = expr_b
        spdx, documents = spdx3_documents(make_graph(comp_a, comp_b))

        objs = documents[DEPS_DOCUMENT].objects
        exprs = {
            o._id: o.simplelicensing_licenseExpression
            for o in objs
            if isinstance(o, spdx.simplelicensing_LicenseExpression)
        }
        assert {expr_a, expr_b}.issubset(exprs.values())

        pkg_ids = {
            o._id: o.name for o in objs if isinstance(o, spdx.software_Package)
        }
        concluded = {}
        for o in objs:
            if (
                isinstance(o, spdx.Relationship)
                and o.relationshipType == spdx.RelationshipType.hasConcludedLicense
                and o.from_._id in pkg_ids
            ):
                concluded[pkg_ids[o.from_._id]] = [exprs[t._id] for t in o.to]
        assert concluded == {"comp-a": [expr_a], "comp-b": [expr_b]}

    def test_none_license_uses_individual_none(self, make_graph, module_component, spdx3_documents):
        comp = module_component("comp-none")
        comp.concluded_license = "NONE"
        spdx, documents = spdx3_documents(make_graph(comp))

        objs = documents[DEPS_DOCUMENT].objects
        expr_vals = [
            o.simplelicensing_licenseExpression
            for o in objs
            if isinstance(o, spdx.simplelicensing_LicenseExpression)
        ]
        assert "NONE" not in expr_vals

        pkg = next(o for o in objs if isinstance(o, spdx.software_Package) and o.name == "comp-none")
        rel = next(
            o
            for o in objs
            if isinstance(o, spdx.Relationship)
            and o.relationshipType == spdx.RelationshipType.hasConcludedLicense
            and o.from_._id == pkg._id
        )
        assert [t._id if hasattr(t, "_id") else t for t in rel.to] == [
            spdx.expandedlicensing_IndividualLicensingInfo.NoneLicense
        ]

// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: Workbench names for the shared snapshot schema model (metadata viewer M3, DQ-0093)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
#pragma once
// The model moved to src/datadict (M4, DQ-0094) so DDICT DIFF / ANOMALIES and
// the Workbench Metadata page read snapshots through one model.
#include "datadict/ddict_schema_model.hpp"

namespace dottalk::workbench {
using dottalk::datadict::MetadataSource;
using dottalk::datadict::metadata_sources;
using dottalk::datadict::MetaField;
using dottalk::datadict::MetaTag;
using dottalk::datadict::MetaRelation;
using dottalk::datadict::MetaEvidence;
using dottalk::datadict::MetaTable;
using dottalk::datadict::MetaFamily;
using dottalk::datadict::MetadataModel;
using dottalk::datadict::inspect_metadata;
using dottalk::datadict::metadata_family_matches;
using dottalk::datadict::metadata_table_matches;
using dottalk::datadict::kIdentityNote;
}

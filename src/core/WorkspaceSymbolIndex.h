#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"

#include <cstddef>
#include <cstdint>

#include <string>
#include <vector>

#include <QAbstractTableModel>
#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // WorkspaceSymbolIndex - Multi-file symbol definition & xref table
    // (mirrors omfcatalog's stateful FIXUPP thread & relocation tracking)
    //=========================================================================

    struct SymbolOccurrence {
        QString        moduleDisplayName;
        QString        kindLabel;
        QString        segmentLabel;
        RecordLocation location;
        bool           isLocal { false };
    };

    struct SymbolCatalogEntry {
        std::string                   rawName;
        QString                       displayName;
        bool                          isDefined { false };
        std::vector<SymbolOccurrence> definitions;
        std::vector<SymbolOccurrence> references;
    };

    struct SymbolIndexOptions {
        bool excludeLocals           { false };
        bool showUnreferencedExterns { false };

        constexpr bool operator==( SymbolIndexOptions const& ) const noexcept = default;
    };

    class WorkspaceSymbolIndex final {

    public:

        void Rebuild( OmfWorkspace const& workspace, SymbolIndexOptions const& options );

        std::vector<SymbolCatalogEntry> const& GetDefinedSymbols( ) const noexcept    { return _defined;    }
        std::vector<SymbolCatalogEntry> const& GetUnresolvedExterns( ) const noexcept { return _unresolved; }

    private:

        std::vector<SymbolCatalogEntry> _defined;
        std::vector<SymbolCatalogEntry> _unresolved;

    };

    //=========================================================================
    // SymbolCatalogModel - QAbstractTableModel for Defined or Unresolved table
    //=========================================================================

    class SymbolCatalogModel final:
        public QAbstractTableModel
    {

        Q_OBJECT

    public:

        enum class Mode:
            std::uint8_t
        {
            Defined,
            Unresolved
        };

        enum Column:
            int
        {
            ColSymbol       = 0,
            ColKind         = 1,
            ColSegment      = 2,
            ColDefinedIn    = 3,
            ColReferencedBy = 4,
            ColRefCount     = 5,
            ColCount        = 6
        };

        SymbolCatalogModel( Mode const mode, QObject* const parent = nullptr );

        void SetEntries( std::vector<SymbolCatalogEntry> entries );

        SymbolCatalogEntry const* GetEntry( int const row ) const noexcept;

        int      rowCount( QModelIndex const& parent = QModelIndex( ) ) const override;
        int      columnCount( QModelIndex const& parent = QModelIndex( ) ) const override;
        QVariant data( QModelIndex const& idx, int const role = Qt::DisplayRole ) const override;
        QVariant headerData( int const section, Qt::Orientation const orientation, int const role = Qt::DisplayRole ) const override;

    private:

        Mode                            _mode;
        std::vector<SymbolCatalogEntry> _entries;

    };

} // namespace OmfExplorer


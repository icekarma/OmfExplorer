#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"

#include <cstdint>

#include <vector>

#include <QAbstractTableModel>
#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // IntegrityValidator - Live OMF structural, checksum & index validator
    //=========================================================================

    enum class DiagnosticSeverity:
        std::uint8_t
    {
        Info,
        Warning,
        Error
    };

    struct DiagnosticItem {
        DiagnosticSeverity severity      { DiagnosticSeverity::Warning };
        int                documentIndex { -1 };
        int                moduleIndex   { -1 };
        RecordLocation     location      {    };
        QString            fileName;
        QString            moduleName;
        QString            recordLabel;
        QString            code;
        QString            message;
    };

    class IntegrityValidator final {

    public:

        static std::vector<DiagnosticItem> ValidateDocument(
            OmfDocument const&     document,
            int const              docIndex,
            DisplaySettings const& settings
        );

        static std::vector<DiagnosticItem> ValidateWorkspace( OmfWorkspace const& workspace );

    };

    //=========================================================================
    // DiagnosticsModel - QAbstractTableModel backing the live Diagnostics dock
    //=========================================================================

    class DiagnosticsModel final:
        public QAbstractTableModel
    {

        Q_OBJECT

    public:

        enum Column:
            int
        {
            ColSeverity = 0,
            ColCode     = 1,
            ColFile     = 2,
            ColModule   = 3,
            ColRecord   = 4,
            ColMessage  = 5,
            ColCount    = 6
        };

        explicit DiagnosticsModel( QObject* const parent = nullptr );

        void SetDiagnostics( std::vector<DiagnosticItem> items );

        DiagnosticItem const* GetItem( int const row ) const noexcept;

        int GetErrorCount( ) const noexcept   { return _errorCount;   }
        int GetWarningCount( ) const noexcept { return _warningCount; }

        int      rowCount( QModelIndex const& parent = QModelIndex( ) ) const override;
        int      columnCount( QModelIndex const& parent = QModelIndex( ) ) const override;
        QVariant data( QModelIndex const& idx, int const role = Qt::DisplayRole ) const override;
        QVariant headerData( int const section, Qt::Orientation const orientation, int const role = Qt::DisplayRole ) const override;

    private:

        std::vector<DiagnosticItem> _items;
        int                         _errorCount   { };
        int                         _warningCount { };

    };

} // namespace OmfExplorer


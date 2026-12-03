#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"

#include <memory>
#include <vector>

#include <QObject>
#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // OmfWorkspace - Manages multiple open OmfDocument instances & settings
    //=========================================================================

    class OmfWorkspace final:
        public QObject
    {

        Q_OBJECT

    public:

        explicit OmfWorkspace( QObject* const parent = nullptr );

        // Opens a file from disk (or returns the existing document index if already open).
        // Returns -1 and populates outError on failure.
        int OpenFile( QString const& filePath, QString* const outError = nullptr );

        int  AddDocument( std::unique_ptr<OmfDocument> document );
        bool CloseDocument( int const docIndex );
        void CloseAll( );

        int                GetDocumentCount( ) const noexcept { return static_cast<int>( _documents.size( ) ); }
        OmfDocument const* GetDocument( int const docIndex ) const noexcept;
        OmfDocument*       GetDocument( int const docIndex ) noexcept;
        int                FindDocumentByPath( QString const& filePath ) const noexcept;

        DisplaySettings const& GetDisplaySettings( ) const noexcept { return _displaySettings; }
        void                   SetDisplaySettings( DisplaySettings const& settings );

        void NotifyDocumentChanged( int const docIndex );

    signals:

        void DocumentAdded( int docIndex );
        void DocumentAboutToBeRemoved( int docIndex );
        void DocumentRemoved( int docIndex );
        void DocumentChanged( int docIndex );
        void DisplaySettingsChanged( );
        void WorkspaceReset( );

    private:

        std::vector<std::unique_ptr<OmfDocument>> _documents;
        DisplaySettings                           _displaySettings;

    };

} // namespace OmfExplorer


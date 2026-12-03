#include "core/OmfWorkspace.h"

#include <cstddef>
#include <exception>
#include <utility>

#include <QFileInfo>

namespace OmfExplorer {

    OmfWorkspace::OmfWorkspace( QObject* const parent ):
        QObject { parent }
    {
        /*empty*/
    }

    int OmfWorkspace::OpenFile( QString const& filePath, QString* const outError ) {
        QString const canonical { QFileInfo( filePath ).absoluteFilePath( ) };
        if ( int const existing { FindDocumentByPath( canonical ) }; existing >= 0 ) {
            return existing;
        }

        try {
            auto doc { OmfDocument::LoadFromFile( canonical, _displaySettings.checksumLoadPolicy ) };
            return AddDocument( std::move( doc ) );
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) {
                *outError = QString::fromUtf8( ex.what( ) );
            }
            return -1;
        }
    }

    int OmfWorkspace::AddDocument( std::unique_ptr<OmfDocument> document ) {
        if ( !document ) {
            return -1;
        }
        int const newIndex { static_cast<int>( _documents.size( ) ) };
        _documents.push_back( std::move( document ) );
        emit DocumentAdded( newIndex );
        return newIndex;
    }

    bool OmfWorkspace::CloseDocument( int const docIndex ) {
        if ( ( docIndex < 0 ) || ( docIndex >= static_cast<int>( _documents.size( ) ) ) ) {
            return false;
        }
        emit DocumentAboutToBeRemoved( docIndex );
        _documents.erase( _documents.begin( ) + docIndex );
        emit DocumentRemoved( docIndex );
        return true;
    }

    void OmfWorkspace::CloseAll( ) {
        if ( _documents.empty( ) ) {
            return;
        }
        _documents.clear( );
        emit WorkspaceReset( );
    }

    OmfDocument const* OmfWorkspace::GetDocument( int const docIndex ) const noexcept {
        if ( ( docIndex < 0 ) || ( docIndex >= static_cast<int>( _documents.size( ) ) ) ) {
            return nullptr;
        }
        return _documents[static_cast<std::size_t>( docIndex )].get( );
    }

    OmfDocument* OmfWorkspace::GetDocument( int const docIndex ) noexcept {
        return const_cast<OmfDocument*>( std::as_const( *this ).GetDocument( docIndex ) );
    }

    int OmfWorkspace::FindDocumentByPath( QString const& filePath ) const noexcept {
        if ( filePath.isEmpty( ) ) {
            return -1;
        }
        QString const target { QFileInfo( filePath ).absoluteFilePath( ) };
#if defined _WIN32
        Qt::CaseSensitivity const cs { Qt::CaseInsensitive };
#else
        Qt::CaseSensitivity const cs { Qt::CaseSensitive   };
#endif
        for ( std::size_t i { }, limit { _documents.size( ) }; i < limit; ++i ) {
            if ( QString::compare( _documents[i]->GetFilePath( ), target, cs ) == 0 ) {
                return static_cast<int>( i );
            }
        }
        return -1;
    }

    void OmfWorkspace::SetDisplaySettings( DisplaySettings const& settings ) {
        if ( _displaySettings == settings ) {
            return;
        }
        _displaySettings = settings;
        emit DisplaySettingsChanged( );
    }

    void OmfWorkspace::NotifyDocumentChanged( int const docIndex ) {
        if ( ( docIndex >= 0 ) && ( docIndex < static_cast<int>( _documents.size( ) ) ) ) {
            emit DocumentChanged( docIndex );
        }
    }

} // namespace OmfExplorer


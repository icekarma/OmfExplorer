#include "core/WorkspaceTreeModel.h"

#include <cstddef>
#include <cstdint>

#include <array>
#include <utility>

#include <QCoreApplication>
#include <QDir>

namespace OmfExplorer {

    namespace {

        QString TrPlural( char const* const sourceText, std::size_t const count ) {
            return QCoreApplication::translate( "OmfExplorer", sourceText, nullptr, static_cast<int>( count ) );
        }

        QString FormatRecordSummary( Omf::OmfRecord const& rec, Omf::OmfModule const* const module, DisplaySettings const& settings ) {
            if ( auto const* hdr { rec.As<Omf::OmfHeaderRecord>( ) }; hdr ) {
                return DecodeToQString( hdr->GetModuleName( ), settings.codePage );
            }
            if ( auto const* rhdr { rec.As<Omf::OmfRheadrRecord>( ) }; rhdr ) {
                return DecodeToQString( rhdr->GetModuleName( ), settings.codePage );
            }
            if ( auto const* lnames { rec.As<Omf::OmfLnamesRecord>( ) }; lnames ) {
                return TrPlural( "%n name(s)", lnames->GetNames( ).size( ) );
            }
            if ( auto const* segdef { rec.As<Omf::OmfSegdefRecord>( ) }; segdef ) {
                QString segName;
                if ( module != nullptr ) {
                    if ( auto const resolved { module->ResolveName( segdef->GetSegmentNameIndex( ) ) }; resolved.has_value( ) ) {
                        segName = DecodeToQString( *resolved, settings.codePage );
                    }
                }
                return segName.isEmpty( )
                    ? QStringLiteral( "Len %1" ).arg( FormatHex( segdef->GetSegmentLength( ) ) )
                    : QStringLiteral( "%1 (%2)" ).arg( segName, FormatHex( segdef->GetSegmentLength( ) ) );
            }
            if ( auto const* grpdef { rec.As<Omf::OmfGrpdefRecord>( ) }; grpdef ) {
                if ( module != nullptr ) {
                    if ( auto const resolved { module->ResolveName( grpdef->GetGroupNameIndex( ) ) }; resolved.has_value( ) ) {
                        return DecodeToQString( *resolved, settings.codePage );
                    }
                }
                return TrPlural( "%n component(s)", grpdef->GetComponents( ).size( ) );
            }
            if ( auto const* pubdef { rec.As<Omf::OmfPubdefRecord>( ) }; pubdef ) {
                auto const& syms { pubdef->GetSymbols( ) };
                if ( syms.size( ) == 1u ) {
                    return FormatSymbolForDisplay( syms[0].name, settings );
                }
                return TrPlural( "%n symbol(s)", syms.size( ) );
            }
            if ( auto const* extdef { rec.As<Omf::OmfExtdefRecord>( ) }; extdef ) {
                auto const& syms { extdef->GetSymbols( ) };
                if ( syms.size( ) == 1u ) {
                    return FormatSymbolForDisplay( syms[0].name, settings );
                }
                return TrPlural( "%n external(s)", syms.size( ) );
            }
            if ( auto const* comdef { rec.As<Omf::OmfComdefRecord>( ) }; comdef ) {
                return TrPlural( "%n communal(s)", comdef->GetSymbols( ).size( ) );
            }
            if ( auto const* cext { rec.As<Omf::OmfCextdefRecord>( ) }; cext ) {
                return TrPlural( "%n COMDAT external(s)", cext->GetExternals( ).size( ) );
            }
            if ( auto const* ledata { rec.As<Omf::OmfLedataRecord>( ) }; ledata ) {
                return QStringLiteral( "Seg#%1 +%2 (%3)" )
                    .arg( ledata->GetSegmentIndex( ).value )
                    .arg( FormatHex( ledata->GetDataOffset( ) ), FormatByteCount( ledata->GetData( ).size( ) ) );
            }
            if ( auto const* lidata { rec.As<Omf::OmfLidataRecord>( ) }; lidata ) {
                return QStringLiteral( "Seg#%1 +%2" )
                    .arg( lidata->GetSegmentIndex( ).value )
                    .arg( FormatHex( lidata->GetDataOffset( ) ) );
            }
            if ( auto const* comdat { rec.As<Omf::OmfComdatRecord>( ) }; comdat ) {
                if ( module != nullptr ) {
                    if ( auto const resolved { module->ResolveName( comdat->GetPublicNameIndex( ) ) }; resolved.has_value( ) ) {
                        return FormatSymbolForDisplay( *resolved, settings );
                    }
                }
                return QStringLiteral( "Name#%1" ).arg( comdat->GetPublicNameIndex( ).value );
            }
            if ( auto const* fixupp { rec.As<Omf::OmfFixuppRecord>( ) }; fixupp ) {
                return TrPlural( "%n subrecord(s)", fixupp->GetSubrecords( ).size( ) );
            }
            if ( auto const* coment { rec.As<Omf::OmfComentRecord>( ) }; coment ) {
                return QStringLiteral( "Class %1 (%2)" )
                    .arg( FormatHex8( coment->GetCommentClass( ) ), FormatByteCount( coment->GetCommentData( ).size( ) ) );
            }
            if ( auto const* msHdr { rec.As<Omf::OmfMsLibHeaderRecord>( ) }; msHdr ) {
                return QStringLiteral( "Page %1, Dict %2" )
                    .arg( FormatByteCount( msHdr->GetPageSize( ) ), TrPlural( "%n block(s)", msHdr->GetDictionaryBlockCount( ) ) );
            }
            return FormatHex8( static_cast<std::uint8_t>( rec.GetRecordType( ) ) );
        }

        QString FormatRecordStatus( Omf::OmfRecord const& rec ) {
            QStringList parts;
            if ( rec.IsDirty( ) ) {
                parts.append( QStringLiteral( "Modified" ) );
            }
            Omf::RecordType const type    { rec.GetRecordType( ) };
            bool const            isMsLib { ( type == Omf::RecordType::MsLibHeader ) || ( type == Omf::RecordType::MsLibEnd ) };
            if ( !isMsLib && !rec.HasValidChecksum( ) ) {
                parts.append( QStringLiteral( "Bad Checksum" ) );
            }
            return parts.join( QStringLiteral( ", " ) );
        }

    } // anonymous namespace

    WorkspaceTreeModel::WorkspaceTreeModel( OmfWorkspace* const workspace, QObject* const parent ):
        QAbstractItemModel { parent                  },
        _workspace         { workspace               },
        _root              { std::make_unique<TreeNode>( ) }
    {
        if ( _workspace != nullptr ) {
            connect( _workspace, &OmfWorkspace::DocumentAdded,          this, &WorkspaceTreeModel::Rebuild );
            connect( _workspace, &OmfWorkspace::DocumentRemoved,        this, &WorkspaceTreeModel::Rebuild );
            connect( _workspace, &OmfWorkspace::DocumentChanged,        this, &WorkspaceTreeModel::Rebuild );
            connect( _workspace, &OmfWorkspace::DisplaySettingsChanged, this, &WorkspaceTreeModel::Rebuild );
            connect( _workspace, &OmfWorkspace::WorkspaceReset,         this, &WorkspaceTreeModel::Rebuild );
        }
        Rebuild( );
    }

    WorkspaceTreeModel::~WorkspaceTreeModel( ) = default;

    void WorkspaceTreeModel::SetViewMode( TreeViewMode const mode ) {
        if ( _viewMode == mode ) {
            return;
        }
        _viewMode = mode;
        Rebuild( );
    }

    WorkspaceTreeModel::TreeNode* WorkspaceTreeModel::_AddChild( TreeNode* const parent, std::unique_ptr<TreeNode> child ) {
        child->parent      = parent;
        child->rowInParent = static_cast<int>( parent->children.size( ) );
        TreeNode* const raw { child.get( ) };
        parent->children.push_back( std::move( child ) );
        return raw;
    }

    void WorkspaceTreeModel::Rebuild( ) {
        beginResetModel( );
        _root = std::make_unique<TreeNode>( );

        if ( _workspace != nullptr ) {
            DisplaySettings const& settings { _workspace->GetDisplaySettings( ) };
            int const              docCount { _workspace->GetDocumentCount( )   };

            for ( int d { }; d < docCount; ++d ) {
                OmfDocument const* const doc { _workspace->GetDocument( d ) };
                if ( doc == nullptr ) {
                    continue;
                }

                Omf::OmfFile const& omfFile { doc->GetFile( ) };

                auto docNode { std::make_unique<TreeNode>( ) };
                docNode->kind          = WorkspaceNodeKind::Document;
                docNode->documentIndex = d;
                docNode->isDirty       = doc->IsDirty( );
                docNode->label         = doc->IsDirty( ) ? ( doc->GetDisplayName( ) + QStringLiteral( " *" ) ) : doc->GetDisplayName( );
                QString const modCountStr { TrPlural( "%n module(s)", omfFile.GetModules( ).size( ) ) };
                docNode->info          = omfFile.IsMsLibrary( )
                    ? QStringLiteral( "MS .LIB (%1)" ).arg( modCountStr )
                    : ( omfFile.IsIntelLibrary( )
                        ? QStringLiteral( "Intel .LIB (%1)" ).arg( modCountStr )
                        : QStringLiteral( ".OBJ (%1)" ).arg( modCountStr ) );
                docNode->offsetOrSize  = TrPlural( "%n record(s)", omfFile.GetRecords( ).size( ) );

                bool docHasBadChecksum { false };
                TreeNode* const docPtr { _AddChild( _root.get( ), std::move( docNode ) ) };

                std::size_t runningOffset { };

                auto makeRecordNode = [&](
                    Omf::OmfRecord const&       rec,
                    Omf::OmfModule const* const mod,
                    RecordLocation const&       loc,
                    std::size_t const           fileOffset
                ) -> std::unique_ptr<TreeNode> {
                    auto node { std::make_unique<TreeNode>( ) };
                    std::string_view const typeName { GetRecordTypeName( rec.GetRecordType( ) ) };
                    node->kind           = WorkspaceNodeKind::Record;
                    node->documentIndex  = d;
                    node->moduleIndex    = loc.moduleIndex;
                    node->category       = GetRecordCategory( rec.GetRecordType( ) );
                    node->location       = loc;
                    node->label          = QStringLiteral( "[%1] %2" )
                        .arg( loc.recordIndex )
                        .arg( QString::fromLatin1( typeName.data( ), static_cast<qsizetype>( typeName.size( ) ) ) );
                    node->info           = FormatRecordSummary( rec, mod, settings );
                    node->offsetOrSize   = settings.showHexOffsets
                        ? QStringLiteral( "%1 (%2)" ).arg( FormatHex( fileOffset, 6 ), FormatByteCount( rec.GetRawPayload( ).size( ) + 4u ) )
                        : QStringLiteral( "%1 (%2)" ).arg( fileOffset ).arg( FormatByteCount( rec.GetRawPayload( ).size( ) + 4u ) );
                    node->status         = FormatRecordStatus( rec );
                    node->isDirty        = rec.IsDirty( );

                    Omf::RecordType const rt      { rec.GetRecordType( ) };
                    bool const            isMsLib { ( rt == Omf::RecordType::MsLibHeader ) || ( rt == Omf::RecordType::MsLibEnd ) };
                    node->hasBadChecksum = !isMsLib && !rec.HasValidChecksum( );
                    return node;
                };

                // Leading wrapper records (e.g., MsLibHeader, Libhed)
                auto const leading { omfFile.GetLeadingRecords( ) };
                for ( std::size_t i { }, limit { leading.size( ) }; i < limit; ++i ) {
                    Omf::OmfRecord const& rec { *leading[i] };
                    RecordLocation const  loc { d, -1, static_cast<int>( i ), true, false };
                    auto                  recNode { makeRecordNode( rec, nullptr, loc, runningOffset ) };
                    docHasBadChecksum = docHasBadChecksum || recNode->hasBadChecksum;
                    _AddChild( docPtr, std::move( recNode ) );
                    runningOffset += 4u + rec.GetRawPayload( ).size( );
                }

                // Modules
                auto const& modules { omfFile.GetModules( ) };
                for ( std::size_t m { }, modLimit { modules.size( ) }; m < modLimit; ++m ) {
                    Omf::OmfModule const& module { modules[m] };

                    auto modNode { std::make_unique<TreeNode>( ) };
                    modNode->kind          = WorkspaceNodeKind::Module;
                    modNode->documentIndex = d;
                    modNode->moduleIndex   = static_cast<int>( m );
                    modNode->label         = ResolveModuleDisplayName( module, m, settings.codePage );
                    modNode->info          = TrPlural( "%n record(s)", module.GetRecords( ).size( ) );
                    modNode->offsetOrSize  = settings.showHexOffsets
                        ? FormatHex( runningOffset, 6 )
                        : QString::number( runningOffset );
                    modNode->isDirty       = module.IsDirty( );

                    bool            modHasBadChecksum { false };
                    TreeNode* const modPtr            { _AddChild( docPtr, std::move( modNode ) ) };

                    auto const recs { module.GetRecords( ) };
                    if ( _viewMode == TreeViewMode::Flat ) {
                        for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                            Omf::OmfRecord const& rec { *recs[r] };
                            RecordLocation const  loc { d, static_cast<int>( m ), static_cast<int>( r ), false, false };
                            auto                  recNode { makeRecordNode( rec, &module, loc, runningOffset ) };
                            modHasBadChecksum = modHasBadChecksum || recNode->hasBadChecksum;
                            _AddChild( modPtr, std::move( recNode ) );
                            runningOffset += 4u + rec.GetRawPayload( ).size( );
                        }
                    } else {
                        constexpr std::size_t kCatCount { static_cast<std::size_t>( RecordCategory::Other ) + 1u };
                        std::array<std::vector<std::unique_ptr<TreeNode>>, kCatCount> buckets;

                        for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                            Omf::OmfRecord const& rec { *recs[r] };
                            RecordLocation const  loc { d, static_cast<int>( m ), static_cast<int>( r ), false, false };
                            auto                  recNode { makeRecordNode( rec, &module, loc, runningOffset ) };
                            modHasBadChecksum = modHasBadChecksum || recNode->hasBadChecksum;
                            std::size_t const catIdx { static_cast<std::size_t>( recNode->category ) };
                            buckets[catIdx].push_back( std::move( recNode ) );
                            runningOffset += 4u + rec.GetRawPayload( ).size( );
                        }

                        for ( std::size_t c { }; c < kCatCount; ++c ) {
                            if ( buckets[c].empty( ) ) {
                                continue;
                            }
                            auto const cat { static_cast<RecordCategory>( c ) };
                            auto catNode { std::make_unique<TreeNode>( ) };
                            catNode->kind          = WorkspaceNodeKind::CategoryGroup;
                            catNode->documentIndex = d;
                            catNode->moduleIndex   = static_cast<int>( m );
                            catNode->category      = cat;
                            catNode->label         = GetRecordCategoryName( cat );
                            catNode->info          = TrPlural( "%n record(s)", buckets[c].size( ) );

                            bool catBad   { false };
                            bool catDirty { false };
                            TreeNode* const catPtr { _AddChild( modPtr, std::move( catNode ) ) };
                            for ( auto& recNode : buckets[c] ) {
                                catBad   = catBad   || recNode->hasBadChecksum;
                                catDirty = catDirty || recNode->isDirty;
                                _AddChild( catPtr, std::move( recNode ) );
                            }
                            catPtr->hasBadChecksum = catBad;
                            catPtr->isDirty        = catDirty;
                        }
                    }

                    modPtr->hasBadChecksum = modHasBadChecksum;
                    if ( modHasBadChecksum ) {
                        modPtr->status = QStringLiteral( "Bad Checksum" );
                    } else if ( modPtr->isDirty ) {
                        modPtr->status = QStringLiteral( "Modified" );
                    }
                    docHasBadChecksum = docHasBadChecksum || modHasBadChecksum;

                    runningOffset += module.GetTrailingLibraryPadding( ).size( );
                }

                // Trailing wrapper records (e.g., MsLibEnd, Libnam, Libloc, Libdic)
                auto const trailing { omfFile.GetTrailingRecords( ) };
                for ( std::size_t i { }, limit { trailing.size( ) }; i < limit; ++i ) {
                    Omf::OmfRecord const& rec { *trailing[i] };
                    RecordLocation const  loc { d, -1, static_cast<int>( i ), false, true };
                    auto                  recNode { makeRecordNode( rec, nullptr, loc, runningOffset ) };
                    docHasBadChecksum = docHasBadChecksum || recNode->hasBadChecksum;
                    _AddChild( docPtr, std::move( recNode ) );
                    runningOffset += 4u + rec.GetRawPayload( ).size( );
                }

                // Trailing MS-DOS .LIB 512-byte hashed dictionary node
                if ( auto const dictBytes { omfFile.GetTrailingLibraryDictionary( ) }; !dictBytes.empty( ) ) {
                    auto dictNode { std::make_unique<TreeNode>( ) };
                    dictNode->kind          = WorkspaceNodeKind::MsLibDictionary;
                    dictNode->documentIndex = d;
                    dictNode->label         = QStringLiteral( "MS-DOS .LIB Hashed Dictionary" );
                    dictNode->info          = TrPlural( "%n block(s)", dictBytes.size( ) / 512u );
                    dictNode->offsetOrSize  = settings.showHexOffsets
                        ? QStringLiteral( "%1 (%2)" ).arg( FormatHex( runningOffset, 6 ), FormatByteCount( dictBytes.size( ) ) )
                        : QStringLiteral( "%1 (%2)" ).arg( runningOffset ).arg( FormatByteCount( dictBytes.size( ) ) );
                    _AddChild( docPtr, std::move( dictNode ) );
                }

                docPtr->hasBadChecksum = docHasBadChecksum;
                if ( docHasBadChecksum ) {
                    docPtr->status = QStringLiteral( "Bad Checksum" );
                } else if ( docPtr->isDirty ) {
                    docPtr->status = QStringLiteral( "Modified" );
                }
            }
        }

        endResetModel( );
    }

    WorkspaceTreeModel::TreeNode const* WorkspaceTreeModel::_NodeFromIndex( QModelIndex const& idx ) const noexcept {
        if ( !idx.isValid( ) ) {
            return _root.get( );
        }
        return static_cast<TreeNode const*>( idx.internalPointer( ) );
    }

    QModelIndex WorkspaceTreeModel::_IndexFromNode( TreeNode const* const node, int const column ) const {
        if ( ( node == nullptr ) || ( node == _root.get( ) ) ) {
            return QModelIndex( );
        }
        return createIndex( node->rowInParent, column, const_cast<TreeNode*>( node ) );
    }

    WorkspaceTreeModel::TreeNode const* WorkspaceTreeModel::_FindNodeByLocation(
        TreeNode const* const node,
        RecordLocation const& loc
    ) const noexcept {
        if ( node == nullptr ) {
            return nullptr;
        }
        if ( ( node->kind == WorkspaceNodeKind::Record ) && ( node->location == loc ) ) {
            return node;
        }
        for ( auto const& child : node->children ) {
            if ( auto const* found { _FindNodeByLocation( child.get( ), loc ) }; found != nullptr ) {
                return found;
            }
        }
        return nullptr;
    }

    QModelIndex WorkspaceTreeModel::FindIndexForLocation( RecordLocation const& loc ) const {
        if ( !loc.IsValid( ) ) {
            return QModelIndex( );
        }
        return _IndexFromNode( _FindNodeByLocation( _root.get( ), loc ) );
    }

    QModelIndex WorkspaceTreeModel::FindIndexForDocument( int const docIndex ) const {
        for ( auto const& child : _root->children ) {
            if ( ( child->kind == WorkspaceNodeKind::Document ) && ( child->documentIndex == docIndex ) ) {
                return _IndexFromNode( child.get( ) );
            }
        }
        return QModelIndex( );
    }

    QModelIndex WorkspaceTreeModel::FindIndexForModule( int const docIndex, int const moduleIndex ) const {
        for ( auto const& docNode : _root->children ) {
            if ( ( docNode->kind == WorkspaceNodeKind::Document ) && ( docNode->documentIndex == docIndex ) ) {
                for ( auto const& child : docNode->children ) {
                    if ( ( child->kind == WorkspaceNodeKind::Module ) && ( child->moduleIndex == moduleIndex ) ) {
                        return _IndexFromNode( child.get( ) );
                    }
                }
            }
        }
        return QModelIndex( );
    }

    QModelIndex WorkspaceTreeModel::index( int const row, int const column, QModelIndex const& parentIdx ) const {
        if ( !hasIndex( row, column, parentIdx ) ) {
            return QModelIndex( );
        }
        TreeNode const* const parentNode { _NodeFromIndex( parentIdx ) };
        if ( ( parentNode == nullptr ) || ( row < 0 ) || ( static_cast<std::size_t>( row ) >= parentNode->children.size( ) ) ) {
            return QModelIndex( );
        }
        return createIndex( row, column, parentNode->children[static_cast<std::size_t>( row )].get( ) );
    }

    QModelIndex WorkspaceTreeModel::parent( QModelIndex const& child ) const {
        if ( !child.isValid( ) ) {
            return QModelIndex( );
        }
        TreeNode const* const node { _NodeFromIndex( child ) };
        if ( ( node == nullptr ) || ( node->parent == nullptr ) || ( node->parent == _root.get( ) ) ) {
            return QModelIndex( );
        }
        return createIndex( node->parent->rowInParent, 0, node->parent );
    }

    int WorkspaceTreeModel::rowCount( QModelIndex const& parentIdx ) const {
        if ( parentIdx.column( ) > 0 ) {
            return 0;
        }
        TreeNode const* const parentNode { _NodeFromIndex( parentIdx ) };
        return ( parentNode != nullptr ) ? static_cast<int>( parentNode->children.size( ) ) : 0;
    }

    int WorkspaceTreeModel::columnCount( QModelIndex const& /*parentIdx*/ ) const {
        return ColCount;
    }

    QVariant WorkspaceTreeModel::data( QModelIndex const& idx, int const role ) const {
        if ( !idx.isValid( ) ) {
            return QVariant( );
        }
        TreeNode const* const node { _NodeFromIndex( idx ) };
        if ( node == nullptr ) {
            return QVariant( );
        }

        if ( role == Qt::DisplayRole ) {
            switch ( idx.column( ) ) {
                case ColName:   return node->label;
                case ColInfo:   return node->info;
                case ColOffset: return node->offsetOrSize;
                case ColStatus: return node->status;
                default:        return QVariant( );
            }
        }

        if ( role == Qt::ToolTipRole ) {
            if ( ( node->kind == WorkspaceNodeKind::Document ) && ( _workspace != nullptr ) ) {
                if ( auto const* doc { _workspace->GetDocument( node->documentIndex ) }; doc != nullptr ) {
                    return doc->GetFilePath( ).isEmpty( ) ? doc->GetDisplayName( ) : QDir::toNativeSeparators( doc->GetFilePath( ) );
                }
            }
            return QStringLiteral( "%1 — %2 %3" ).arg( node->label, node->info, node->offsetOrSize ).trimmed( );
        }

        switch ( role ) {
            case NodeKindRole:       return QVariant::fromValue( node->kind );
            case RecordLocationRole: return QVariant::fromValue( node->location );
            case DocumentIndexRole:  return node->documentIndex;
            case ModuleIndexRole:    return node->moduleIndex;
            case HasBadChecksumRole: return node->hasBadChecksum;
            case IsDirtyRole:        return node->isDirty;
            default:                 return QVariant( );
        }
    }

    QVariant WorkspaceTreeModel::headerData( int const section, Qt::Orientation const orientation, int const role ) const {
        if ( ( orientation != Qt::Horizontal ) || ( role != Qt::DisplayRole ) ) {
            return QVariant( );
        }
        switch ( section ) {
            case ColName:   return QStringLiteral( "Item"           );
            case ColInfo:   return QStringLiteral( "Summary"        );
            case ColOffset: return QStringLiteral( "Offset / Size"  );
            case ColStatus: return QStringLiteral( "Status"         );
            default:        return QVariant( );
        }
    }

    Qt::ItemFlags WorkspaceTreeModel::flags( QModelIndex const& idx ) const {
        if ( !idx.isValid( ) ) {
            return Qt::NoItemFlags;
        }
        return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    }

} // namespace OmfExplorer

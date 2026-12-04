#include "core/UndoCommands.h"

#include "core/OmfDocument.h"

#include <utility>

namespace OmfExplorer {

    //=========================================================================
    // UndoCommand / CompositeUndoCommand
    //=========================================================================

    UndoCommand::UndoCommand( QString text ):
        _text { std::move( text ) }
    {
        /*empty*/
    }

    CompositeUndoCommand::CompositeUndoCommand( QString text ):
        UndoCommand { std::move( text ) }
    {
        /*empty*/
    }

    void CompositeUndoCommand::AddChild( std::unique_ptr<UndoCommand> child ) {
        if ( child ) {
            _children.push_back( std::move( child ) );
        }
    }

    void CompositeUndoCommand::Redo( ) {
        for ( auto& child : _children ) {
            child->Redo( );
        }
    }

    void CompositeUndoCommand::Undo( ) {
        for ( auto it { _children.rbegin( ) }; it != _children.rend( ); ++it ) {
            ( *it )->Undo( );
        }
    }

    //=========================================================================
    // UndoStack
    //=========================================================================

    UndoStack::UndoStack( QObject* const parent ):
        QObject { parent }
    {
        /*empty*/
    }

    void UndoStack::Push( std::unique_ptr<UndoCommand> command ) {
        if ( !command ) {
            return;
        }

        if ( _macroDepth > 0 ) {
            command->Redo( );
            _activeMacro->AddChild( std::move( command ) );
            return;
        }

        bool const wasClean { IsClean( ) };

        // Truncate any redo history beyond _index
        if ( _index < _commands.size( ) ) {
            _commands.resize( _index );
            if ( _cleanIndex > static_cast<int>( _index ) ) {
                _cleanIndex = -1;
            }
        }

        command->Redo( );
        _commands.push_back( std::move( command ) );
        _index = _commands.size( );

        _EmitStateChanges( );
        if ( wasClean != IsClean( ) ) {
            emit CleanChanged( IsClean( ) );
        }
    }

    void UndoStack::BeginMacro( QString const& text ) {
        if ( _macroDepth == 0 ) {
            _activeMacro = std::make_unique<CompositeUndoCommand>( text );
        }
        ++_macroDepth;
    }

    void UndoStack::EndMacro( ) {
        if ( _macroDepth <= 0 ) {
            return;
        }
        --_macroDepth;
        if ( _macroDepth == 0 ) {
            auto macro { std::move( _activeMacro ) };
            if ( macro && !macro->IsEmpty( ) ) {
                bool const wasClean { IsClean( ) };
                if ( _index < _commands.size( ) ) {
                    _commands.resize( _index );
                    if ( _cleanIndex > static_cast<int>( _index ) ) {
                        _cleanIndex = -1;
                    }
                }
                // Children were already executed during Push() inside the macro
                _commands.push_back( std::move( macro ) );
                _index = _commands.size( );
                _EmitStateChanges( );
                if ( wasClean != IsClean( ) ) {
                    emit CleanChanged( IsClean( ) );
                }
            }
        }
    }

    QString UndoStack::GetUndoText( ) const {
        if ( !CanUndo( ) ) {
            return { };
        }
        return _commands[_index - 1u]->GetText( );
    }

    QString UndoStack::GetRedoText( ) const {
        if ( !CanRedo( ) ) {
            return { };
        }
        return _commands[_index]->GetText( );
    }

    void UndoStack::Undo( ) {
        if ( !CanUndo( ) || ( _macroDepth > 0 ) ) {
            return;
        }
        bool const wasClean { IsClean( ) };
        --_index;
        _commands[_index]->Undo( );
        _EmitStateChanges( );
        if ( wasClean != IsClean( ) ) {
            emit CleanChanged( IsClean( ) );
        }
    }

    void UndoStack::Redo( ) {
        if ( !CanRedo( ) || ( _macroDepth > 0 ) ) {
            return;
        }
        bool const wasClean { IsClean( ) };
        _commands[_index]->Redo( );
        ++_index;
        _EmitStateChanges( );
        if ( wasClean != IsClean( ) ) {
            emit CleanChanged( IsClean( ) );
        }
    }

    void UndoStack::Clear( ) {
        bool const wasClean { IsClean( ) };
        _commands.clear( );
        _index       = 0u;
        _cleanIndex  = 0;
        _activeMacro.reset( );
        _macroDepth  = 0;
        _EmitStateChanges( );
        if ( wasClean != IsClean( ) ) {
            emit CleanChanged( IsClean( ) );
        }
    }

    void UndoStack::SetClean( ) {
        bool const wasClean { IsClean( ) };
        _cleanIndex = static_cast<int>( _index );
        if ( !wasClean ) {
            emit CleanChanged( true );
        }
        _EmitStateChanges( );
    }

    void UndoStack::_EmitStateChanges( ) {
        emit StackChanged( );
    }

    //=========================================================================
    // ModifyRecordCommand
    //=========================================================================

    ModifyRecordCommand::ModifyRecordCommand(
        OmfDocument* const              document,
        RecordLocation const&           location,
        std::unique_ptr<Omf::OmfRecord> newRecord,
        QString                         text
    ):
        UndoCommand   { std::move( text )      },
        _document     { document               },
        _location     { location               },
        _storedRecord { std::move( newRecord ) }
    {
        /*empty*/
    }

    void ModifyRecordCommand::Redo( ) {
        if ( ( _document == nullptr ) || !_storedRecord ) {
            return;
        }
        _storedRecord = _document->ReplaceRecordAt( _location, std::move( _storedRecord ) );
    }

    void ModifyRecordCommand::Undo( ) {
        if ( ( _document == nullptr ) || !_storedRecord ) {
            return;
        }
        _storedRecord = _document->ReplaceRecordAt( _location, std::move( _storedRecord ) );
    }

    //=========================================================================
    // InsertRecordCommand
    //=========================================================================

    InsertRecordCommand::InsertRecordCommand(
        OmfDocument* const              document,
        int const                       moduleIndex,
        int const                       insertIndex,
        std::unique_ptr<Omf::OmfRecord> record,
        QString                         text
    ):
        UndoCommand  { std::move( text )   },
        _document    { document            },
        _moduleIndex { moduleIndex         },
        _insertIndex { insertIndex         },
        _record      { std::move( record ) }
    {
        /*empty*/
    }

    void InsertRecordCommand::Redo( ) {
        if ( ( _document == nullptr ) || !_record ) {
            return;
        }
        auto& modules { _document->GetFile( ).GetModules( ) };
        if ( ( _moduleIndex >= 0 ) && ( static_cast<std::size_t>( _moduleIndex ) < modules.size( ) ) ) {
            modules[static_cast<std::size_t>( _moduleIndex )].InsertRecord(
                static_cast<std::size_t>( _insertIndex ),
                std::move( _record )
            );
        }
    }

    void InsertRecordCommand::Undo( ) {
        if ( _document == nullptr ) {
            return;
        }
        auto& modules { _document->GetFile( ).GetModules( ) };
        if ( ( _moduleIndex >= 0 ) && ( static_cast<std::size_t>( _moduleIndex ) < modules.size( ) ) ) {
            _record = modules[static_cast<std::size_t>( _moduleIndex )].TakeRecord(
                static_cast<std::size_t>( _insertIndex )
            );
        }
    }

    //=========================================================================
    // RemoveRecordCommand
    //=========================================================================

    RemoveRecordCommand::RemoveRecordCommand(
        OmfDocument* const document,
        int const          moduleIndex,
        int const          removeIndex,
        QString            text
    ):
        UndoCommand  { std::move( text ) },
        _document    { document          },
        _moduleIndex { moduleIndex       },
        _removeIndex { removeIndex       }
    {
        /*empty*/
    }

    void RemoveRecordCommand::Redo( ) {
        if ( _document == nullptr ) {
            return;
        }
        auto& modules { _document->GetFile( ).GetModules( ) };
        if ( ( _moduleIndex >= 0 ) && ( static_cast<std::size_t>( _moduleIndex ) < modules.size( ) ) ) {
            _removedRecord = modules[static_cast<std::size_t>( _moduleIndex )].TakeRecord(
                static_cast<std::size_t>( _removeIndex )
            );
        }
    }

    void RemoveRecordCommand::Undo( ) {
        if ( ( _document == nullptr ) || !_removedRecord ) {
            return;
        }
        auto& modules { _document->GetFile( ).GetModules( ) };
        if ( ( _moduleIndex >= 0 ) && ( static_cast<std::size_t>( _moduleIndex ) < modules.size( ) ) ) {
            modules[static_cast<std::size_t>( _moduleIndex )].InsertRecord(
                static_cast<std::size_t>( _removeIndex ),
                std::move( _removedRecord )
            );
        }
    }

    //=========================================================================
    // MoveRecordCommand
    //=========================================================================

    MoveRecordCommand::MoveRecordCommand(
        OmfDocument* const document,
        int const          moduleIndex,
        int const          fromIndex,
        int const          toIndex,
        QString            text
    ):
        UndoCommand  { std::move( text ) },
        _document    { document          },
        _moduleIndex { moduleIndex       },
        _fromIndex   { fromIndex         },
        _toIndex     { toIndex           }
    {
        /*empty*/
    }

    void MoveRecordCommand::Redo( ) {
        if ( _document == nullptr ) {
            return;
        }
        auto& modules { _document->GetFile( ).GetModules( ) };
        if ( ( _moduleIndex >= 0 ) && ( static_cast<std::size_t>( _moduleIndex ) < modules.size( ) ) ) {
            modules[static_cast<std::size_t>( _moduleIndex )].MoveRecord(
                static_cast<std::size_t>( _fromIndex ),
                static_cast<std::size_t>( _toIndex )
            );
        }
    }

    void MoveRecordCommand::Undo( ) {
        if ( _document == nullptr ) {
            return;
        }
        auto& modules { _document->GetFile( ).GetModules( ) };
        if ( ( _moduleIndex >= 0 ) && ( static_cast<std::size_t>( _moduleIndex ) < modules.size( ) ) ) {
            modules[static_cast<std::size_t>( _moduleIndex )].MoveRecord(
                static_cast<std::size_t>( _toIndex ),
                static_cast<std::size_t>( _fromIndex )
            );
        }
    }

} // namespace OmfExplorer


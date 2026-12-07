#pragma once

#include "core/OmfTypes.h"

#include <omf/Omf.h>

#include <cstddef>

#include <memory>
#include <optional>
#include <vector>

#include <QObject>
#include <QString>

namespace OmfExplorer {

    class OmfDocument;

    //=========================================================================
    // UndoCommand / UndoStack - Headless Qt6::Core-only Undo/Redo engine
    //=========================================================================

    class UndoCommand {

    public:

        explicit UndoCommand( QString text );
        virtual ~UndoCommand( ) = default;

        QString const& GetText( ) const noexcept { return _text; }

        virtual void Redo( ) = 0;
        virtual void Undo( ) = 0;

    private:

        QString _text;

    };

    class CompositeUndoCommand final:
        public UndoCommand
    {

    public:

        explicit CompositeUndoCommand( QString text );

        void AddChild( std::unique_ptr<UndoCommand> child );
        bool IsEmpty( ) const noexcept { return _children.empty( ); }

        void Redo( ) override;
        void Undo( ) override;

    private:

        std::vector<std::unique_ptr<UndoCommand>> _children;

    };

    class UndoStack final:
        public QObject
    {

        Q_OBJECT

    public:

        explicit UndoStack( QObject* const parent = nullptr );

        // Pushes a command and immediately executes Redo().
        // If a macro is open, executes Redo() and appends to the open macro.
        void Push( std::unique_ptr<UndoCommand> command );

        void BeginMacro( QString const& text );
        void EndMacro( );

        bool CanUndo( ) const noexcept { return _index > 0u; }
        bool CanRedo( ) const noexcept { return _index < _commands.size( ); }

        QString GetUndoText( ) const;
        QString GetRedoText( ) const;

        void Undo( );
        void Redo( );
        void Clear( );

        void SetClean( );
        bool IsClean( ) const noexcept { return _cleanIndex == static_cast<int>( _index ); }

        std::size_t GetCount( ) const noexcept { return _commands.size( ); }
        std::size_t GetIndex( ) const noexcept { return _index;            }

    signals:

        void StackChanged( );
        void CleanChanged( bool isClean );

    private:

        void _EmitStateChanges( );

        std::vector<std::unique_ptr<UndoCommand>> _commands;
        std::size_t                               _index       { 0u    };
        int                                       _cleanIndex  { 0     };
        std::unique_ptr<CompositeUndoCommand>     _activeMacro;
        int                                       _macroDepth  { 0     };

    };

    //=========================================================================
    // Concrete OMF record undo commands (snapshot-based via OmfRecord::Clone)
    //=========================================================================

    class ModifyRecordCommand final:
        public UndoCommand
    {

    public:

        ModifyRecordCommand(
            OmfDocument* const           document,
            RecordLocation const&        location,
            std::unique_ptr<Omf::OmfRecord> newRecord,
            QString                      text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument*                    _document;
        RecordLocation                  _location;
        std::unique_ptr<Omf::OmfRecord> _storedRecord;

    };

    class InsertRecordCommand final:
        public UndoCommand
    {

    public:

        InsertRecordCommand(
            OmfDocument* const              document,
            int const                       moduleIndex,
            int const                       insertIndex,
            std::unique_ptr<Omf::OmfRecord> record,
            QString                         text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument*                    _document;
        int                             _moduleIndex;
        int                             _insertIndex;
        std::unique_ptr<Omf::OmfRecord> _record;

    };

    class RemoveRecordCommand final:
        public UndoCommand
    {

    public:

        RemoveRecordCommand(
            OmfDocument* const document,
            int const          moduleIndex,
            int const          removeIndex,
            QString            text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument*                    _document;
        int                             _moduleIndex;
        int                             _removeIndex;
        std::unique_ptr<Omf::OmfRecord> _removedRecord;

    };

    class MoveRecordCommand final:
        public UndoCommand
    {

    public:

        MoveRecordCommand(
            OmfDocument* const document,
            int const          moduleIndex,
            int const          fromIndex,
            int const          toIndex,
            QString            text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument* _document;
        int          _moduleIndex;
        int          _fromIndex;
        int          _toIndex;

    };

    //=========================================================================
    // Concrete .LIB / multi-module undo commands
    //=========================================================================

    class InsertModuleCommand final:
        public UndoCommand
    {

    public:

        InsertModuleCommand(
            OmfDocument* const document,
            int const          insertIndex,
            Omf::OmfModule     module,
            QString            text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument*                  _document;
        int                           _insertIndex;
        std::optional<Omf::OmfModule> _module;

    };

    class RemoveModuleCommand final:
        public UndoCommand
    {

    public:

        RemoveModuleCommand(
            OmfDocument* const document,
            int const          removeIndex,
            QString            text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument*                  _document;
        int                           _removeIndex;
        std::optional<Omf::OmfModule> _removedModule;

    };

    class ReplaceModuleCommand final:
        public UndoCommand
    {

    public:

        ReplaceModuleCommand(
            OmfDocument* const document,
            int const          moduleIndex,
            Omf::OmfModule     newModule,
            QString            text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        void _Swap( );

        OmfDocument*                  _document;
        int                           _moduleIndex;
        std::optional<Omf::OmfModule> _storedModule;

    };

    class MoveModuleCommand final:
        public UndoCommand
    {

    public:

        MoveModuleCommand(
            OmfDocument* const document,
            int const          fromIndex,
            int const          toIndex,
            QString            text
        );

        void Redo( ) override;
        void Undo( ) override;

    private:

        OmfDocument* _document;
        int          _fromIndex;
        int          _toIndex;

    };

} // namespace OmfExplorer


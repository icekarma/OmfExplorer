#include "ui/MainWindow.h"

#include <QApplication>
#include <QStringList>

int main( int argc, char* argv[] ) {
    QApplication app( argc, argv );
    QCoreApplication::setOrganizationName( QStringLiteral( "ZiveTechnologyResearch" ) );
    QCoreApplication::setApplicationName( QStringLiteral( "OmfExplorer" ) );
    QCoreApplication::setApplicationVersion( QStringLiteral( "0.1.0" ) );

    OmfExplorer::MainWindow window;
    window.show( );

    QStringList const args { QCoreApplication::arguments( ) };
    if ( args.size( ) > 1 ) {
        window.OpenFiles( args.mid( 1 ) );
    }

    return app.exec( );
}


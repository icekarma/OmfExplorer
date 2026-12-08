#include "core/OmfTypes.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QLocale>
#include <QStringList>
#include <QTranslator>

int main( int argc, char* argv[] ) {
    QApplication app( argc, argv );
    QCoreApplication::setOrganizationName( QStringLiteral( "ZiveTechnologyResearch" ) );
    QCoreApplication::setApplicationName( QStringLiteral( "OmfExplorer" ) );
    QCoreApplication::setApplicationVersion( QStringLiteral( "0.1.0" ) );

    OmfExplorer::InstallEnglishPluralFallback( );

    // Load optional locale translation catalog (.qm) if present; takes precedence over fallback
    QTranslator localeTranslator;
    if ( localeTranslator.load( QLocale( ), QStringLiteral( "omfexplorer" ), QStringLiteral( "_" ), QCoreApplication::applicationDirPath( ) + QStringLiteral( "/translations" ) ) ) {
        app.installTranslator( &localeTranslator );
    }

    OmfExplorer::MainWindow window;
    window.show( );

    QStringList const args { QCoreApplication::arguments( ) };
    if ( args.size( ) > 1 ) {
        window.OpenFiles( args.mid( 1 ) );
    }

    return app.exec( );
}


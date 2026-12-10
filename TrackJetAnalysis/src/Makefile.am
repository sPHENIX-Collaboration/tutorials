AUTOMAKE_OPTIONS = foreign

AM_CPPFLAGS = \
  -I$(includedir) \
  -isystem$(OFFLINE_MAIN)/include \
  -isystem$(ROOTSYS)/include

AM_LDFLAGS = \
  -L$(libdir) \
  -L$(OFFLINE_MAIN)/lib \
  -L$(OFFLINE_MAIN)/lib64

pkginclude_HEADERS = \
  TrackJetAnalysis.h

lib_LTLIBRARIES = \
  libTrackJetAnalysis.la

libTrackJetAnalysis_la_SOURCES = \
  TrackJetAnalysis.cc

libTrackJetAnalysis_la_LIBADD = \
  -lphool \
  -lSubsysReco \
  -lfun4all \
  -lcalo_io \
  -lcalotrigger \
  -lcalotrigger_io \
  -lglobalvertex_io \
  -ljetbase_io \
  -ltrack_io \
  -ltrackbase_historic_io \
  -ltrackbase_historic

BUILT_SOURCES = testexternals.cc

noinst_PROGRAMS = \
  testexternals

testexternals_SOURCES = testexternals.cc
testexternals_LDADD   = libTrackJetAnalysis.la

testexternals.cc:
	echo "//*** this is a generated file. Do not commit, do not edit" > $@
	echo "int main()" >> $@
	echo "{" >> $@
	echo "  return 0;" >> $@
	echo "}" >> $@

clean-local:
	rm -f $(BUILT_SOURCES)

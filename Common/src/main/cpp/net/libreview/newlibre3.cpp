/*      This file is part of Juggluco, an Android app to receive and display         */
/*      glucose values from Freestyle Libre 2 and 3 sensors.                         */
/*                                                                                   */
/*      Copyright (C) 2021 Jaap Korthals Altes <jaapkorthalsaltes@gmail.com>         */
/*                                                                                   */
/*      Juggluco is free software: you can redistribute it and/or modify             */
/*      it under the terms of the GNU General Public License as published            */
/*      by the Free Software Foundation, either version 3 of the License, or         */
/*      (at your option) any later version.                                          */
/*                                                                                   */
/*      Juggluco is distributed in the hope that it will be useful, but              */
/*      WITHOUT ANY WARRANTY; without even the implied warranty of                   */
/*      MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.                         */
/*      See the GNU General Public License for more details.                         */
/*                                                                                   */
/*      You should have received a copy of the GNU General Public License            */
/*      along with Juggluco. If not, see <https://www.gnu.org/licenses/>.            */
/*                                                                                   */
/*      Fri Jan 27 12:39:13 CET 2023                                                 */


#ifndef WEAROS

#include <cctype>
#include <cstdint>
#include <string>
#include <cstdio>
#include <cstring>
#include <ctime>
#include  <inttypes.h>
#include <memory>
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <utility>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "sensoren.hpp"
#include "settings/settings.hpp"
#include "SensorGlucoseData.hpp"
#include "share/serial.hpp"
#include "primarysensor.hpp"
#include "libreview.hpp"
#include "calibrate/Calibrator.hpp"
#ifdef LIBRENUMBERS
#include "librenumbers.hpp"
#endif

#include "librelog.hpp"

extern char *localestr;

#define addarray(x) memcpy(uitptr,x,sizeof(x)-1);uitptr+=(sizeof(x)-1);
constexpr const char startheader[]=R"({
  "DeviceData": {
    "deviceSettings": {
      "factoryConfig": {
        "UOM": ")";
constexpr const char afterunit[]=R"("
      },
      "firmwareVersion": "3.3.0",
      "miscellaneous": {
        "selectedLanguage": ")";
constexpr const char afterlang[]=R"(",
        "valueGlucoseTargetRangeLowInMgPerDl": )";
constexpr const char afterlowtarget[]=R"(,
        "valueGlucoseTargetRangeHighInMgPerDl": )";
constexpr const char	afterhightarget[]=R"(,
        "selectedTimeFormat": ")";//24hr 
constexpr const char afterhours[]=R"(hr",
        "selectedCarbType": "grams of carbs"
      },
      "timestamp": ")";//2022-10-18T11:57:31.795+02:00
constexpr const char aftertimestamp[]=R"("
    },
    "header": {
      "device": {
        "hardwareDescriptor": ")";//RMX2202 
constexpr const char afterhardware[]=R"(",
        "hardwareName": ")";//realme
constexpr const char afterhardname[]=R"(",
        "modelName": "com.freestylelibre3.app.de",
        "osType": "Android",
        "osVersion": ")";//31
constexpr const char afterosversion[]=R"(",
        "uniqueIdentifier": ")";//2977dec2-492a-11ea-9702-0242ac110002 
constexpr const char afteridentifier[]=R"("
      }
    },
    "measurementLog": {
      "capabilities": [
        "scheduledContinuousGlucose",
        "unscheduledContinuousGlucose",
        "currentGlucose",
        "insulin",
        "food",
        "generic-com.abbottdiabetescare.informatics.exercise",
        "generic-com.abbottdiabetescare.informatics.ondemandalarm.low",
        "generic-com.abbottdiabetescare.informatics.ondemandalarm.high",
        "generic-com.abbottdiabetescare.informatics.ondemandalarm.projectedlow",
        "generic-com.abbottdiabetescare.informatics.ondemandalarm.projectedhigh",
        "generic-com.abbottdiabetescare.informatics.customnote",
        "generic-com.abbottdiabetescare.informatics.sensorstart",
        "generic-com.abbottdiabetescare.informatics.sensorEnd",
        "generic-com.abbottdiabetescare.informatics.isfGlucoseAlarm",
        "generic-com.abbottdiabetescare.informatics.alarmSetting",
        "generic-com.abbottdiabetescare.informatics.bleDisconnect",
        "generic-com.abbottdiabetescare.informatics.bleReconnect",
        "generic-com.abbottdiabetescare.informatics.error"
      ],
      "currentGlucoseEntries": [)";
static constexpr const char 	afterentries[]=R"(],
      "foodEntries": [)";
static constexpr const char 	afterFoodentries[]=R"(],
      "genericEntries": [)";
static constexpr const char aftergeneric[]=R"(],
      "insulinEntries": [)";
static constexpr const char afterinsulin[]=R"(],
      "scheduledContinuousGlucoseEntries": [)";


int historyformat(char *buf,const char *factime,const int64_t num,const char *stamp,float value) {
constexpr const char entry[]=R"(
	{
          "extendedProperties": {
            "canMerge": true,
            "isFirstAfterTimeChange": false,
            "factoryTimestamp": "%s"
          },
          "recordNumber": %)" PRId64 R"(,
          "timestamp": "%s",
          "valueInMgPerDl": %.1f
        })";
return sprintf(buf,entry, factime,num,stamp, value);
}




#ifdef NDEBUG
#define EXTRATIME 15
#else
#define EXTRATIME 0
#endif
static_assert(sizeof(long long)==sizeof(int64_t), "");
/* LibreView gets the value Juggluco shows and passes on (widget, Viewer, AAPS):
 * the stream value, calibrated when calibration is on and the sensor has a
 * calibration, else raw (as glucoselong() in g.cpp). For a history value that is
 * the stream value of the same minute: Libre 3 keeps its stream by lifeCount and
 * a history value carries the lifeCount of its minute. Without that stream value,
 * e.g. history read back after a gap, the history value, calibrated the same way.
 * The calibration in force when sending is used. kind: 'c' calibrated stream,
 * 's' raw stream, 'k' calibrated history, 'h' raw history. */
struct shownvalue {
	int mgdL;
	char kind;
	};
static shownvalue streamshown(const SensorGlucoseData *sens,const ScanData *poll) {
	auto cali=make_calibrator<ScanData>(sens);
	if(const double val=cali.calibrateNow(*poll);!std::isnan(val))
		return {(int)std::lround(val),'c'};
	return {(int)poll->getmgdL(),'s'};
	}
static shownvalue historyshown(const SensorGlucoseData *sens,const Glucose *gl) {
	const int id=gl->getid();
	const int start=sens->getStreamStart();
	const std::span<const ScanData> polls=sens->getPolldata();
	if(id>=start&&(id-start)<(int)polls.size()) {
		const ScanData *poll=&polls[id-start];
		if(poll->getid()==(uint32_t)id&&poll->valid(0))
			return streamshown(sens,poll);
		}
	auto cali=make_calibrator<Glucose>(sens);
	if(const double val=cali.calibrateNow(*gl);!std::isnan(val))
		return {(int)std::lround(val),'k'};
	return {(int)gl->getmgdL(),'h'};
	}
static int histel3_2str(const Glucose *el,const int64_t histor,char *buf,const int mgdL) {
	char gmttime[25+EXTRATIME];
	auto tim=el->gettime();
	int mil=getmmsec();
	TdatestringGMT(tim,mil,gmttime);
	char timestr[30+EXTRATIME];
	Tdatestringlocal(tim,mil,timestr);
	return historyformat(buf,gmttime,mkhistrecord(histor,el->getid()),timestr,(float)mgdL);
	}



template<class T>
int64_t libreviewHistorAlg(const T *sensorid,int start, int shift) {
        int64_t  uit = 0;
        const char *str=sensorid->data();
        const int len= sensorid->size();
        for(int it = start; it <len ; it++) {
           uit = (uit << 5) | unalf(str[it]);
           }
        return  (uit << shift);
    }
template<class T>
int64_t libreviewHistor3(const T *sensorid) {
        return libreviewHistorAlg(sensorid,0,19) ;
        }

int64_t libreviewHistor(const sensorname_t *sensorid) {
        return libreviewHistorAlg(sensorid,1,14) ;
    }
int64_t libreviewSensorNameID(SensorGlucoseData *sens) {
	auto name=sens->showsensorname();
	return libreviewHistor3(&name);
	}
static constexpr const char onecurrent[]=R"(
        {
          "extendedProperties": {
            "trendArrow": "%s",
            "isActionable": true,
            "isViewed": %s,
            "factoryTimestamp": "%s",
            "isFirstAfterTimeChange": false
          },
          "recordNumber": %)" PRId64 R"(,
          "timestamp": "%s",
          "valueInMgPerDl": %.1f
        })";

static constexpr const char onesensorstart[]=R"(
        {
          "type": "com.abbottdiabetescare.informatics.sensorstart",
          "extendedProperties": {
            "factoryTimestamp": "%s",
            "puckGen": 0,
            "wearDuration": 21600,
            "warmupTime": 60,
            "productType": 4
          },
          "recordNumber": %)" PRId64 R"(,
          "timestamp": "%s"
        })";
int addsensorstart(char *buf,uint32_t nu,int mil,SensorGlucoseData *sens)  {
	if(!sens)
		return 0;
	if(sens->getinfo()->sendsensorstart)
		return 0;
	int newmil=mil+20;
	if(mil<500&&newmil>=500)
		++nu;
	auto polls=sens->getPolldata();
	time_t start=0;
	for(int i=0;i<polls.size();i++) {
		const ScanData &el=polls[i];
		if(el.current(i)) {
			start=el.gettime();
			break;
			}
		}
	if(!start)
		return 0;
	char startGMT[25+EXTRATIME];
	TdatestringGMT(start,startGMT);
	char nowtimestr[30+EXTRATIME];
	Tdatestringlocal(nu,newmil,nowtimestr);
	int64_t histor=libreviewSensorNameID(sens);
	return sprintf(buf,onesensorstart,startGMT,histor,nowtimestr);
	}

extern time_t lastviewtime;
extern time_t nexttimeviewed;

extern bool getisviewed(time_t wastime) ;
bool getisviewed(time_t wastime) {
	bool viewed;
	if(settings->data()->libreIsViewed
#ifdef NOTALLVIES
	&&wastime>nexttimeviewed
#endif
			)
	{
		int diff=((long long)wastime-lastviewtime);
		viewed=abs(diff)<60;
		LIBRELOGGER("diff=%d viewed=%d\n",diff,viewed);
		if(viewed) {
//			nexttimeviewed=wastime+betweenviews;
			return true;
			}
		}
	return false;
	}
static int addcurrent(char *buf,int64_t histor,const SensorGlucoseData *sens,const ScanData *el,bool &viewed) {
	char gmttime[25+EXTRATIME];
	auto tim=el->gettime();
	int mil=getmmsec();
	TdatestringGMT(tim,mil,gmttime);
	char timestr[30+EXTRATIME];
	Tdatestringlocal(tim,mil,timestr);
	int64_t recordnum=mkhistrecord(histor,el->getid());
	viewed=getisviewed(tim) ;
	const char *isviewed=viewed?"true":"false";
	return sprintf(buf,onecurrent, trendName[el->tr],isviewed,gmttime,recordnum,timestr,(float)streamshown(sens,el).mgdL);
	}
//uint16_t lastLifeCountReceived;



static int sendallcurrent(uint32_t nu,SensorGlucoseData *sens,char *buf,int *lastsend,bool &viewed) { 
	if(!sens)
		return 0;
	 int start=sens->getinfo()->libreviewScan;
	int pollstart= sens->getStreamStart();
//	 int ends=sens->getinfo()->lastLifeCountReceived;
	int		ends=sens->pollcount()-1;
	LIBRELOGGER("%s pollstart=%d libreviewScan=%d ends=%d\n",sens->showsensorname().data(),pollstart,start,ends);
//	if(ends==0) {
//		}
	*lastsend=ends;	
	if(start<pollstart)
		start=pollstart;
	LIBRELOGGER("start=%d ends=%d\n",start,ends);
	if(start>ends)
		return 0;
	const ScanData *startstream=sens->beginpolls();
	const char *sensname=sens->sensorname()->data();
	for(int i=ends;i>=start;i--) {
		const ScanData *el=startstream+i;
		//per-value primary routing: the reported current glucose must belong to
		//the primary time series (no warm-up value of a parallel sensor)
		if(el->current(i)&&primarysensor::allowedat(sensname,el->gettime())) {
			int64_t histor=libreviewSensorNameID(sens);
			int wrote=addcurrent(buf,histor,sens,el,viewed);
			return wrote;
			}
		}
	return 0;
	}
/* A skip covers a time window: from the start the user chose (normally the
 * moment of pausing) to the end the user chose (normally the moment of
 * resuming; an earlier end lets the values after it go). Values in it never go to
 * LibreView, also when the sensor delivers them only later: Libre 3 history
 * reaches the phone about 20 minutes after its time. Values before the window
 * stay queued and are sent. Every skip is a line of libreview-skips.csv in the
 * sensor directory (skippedAt,firstTime,lastTime,count); the Viewer's LibreView
 * view leaves the same windows out. */
extern const char libreviewskipsname[];
const char libreviewskipsname[]="libreview-skips.csv";
struct skipwindow {
	uint32_t from,to;
	};
typedef std::vector<skipwindow> skipwindows;
static std::mutex skipmutex;
static std::map<std::string,skipwindows> skipcache;
static skipwindows &cachedwindows(const SensorGlucoseData *sens) { //with skipmutex held
	const std::string &dir=sens->getsensordir();
	if(auto found=skipcache.find(dir);found!=skipcache.end())
		return found->second;
	skipwindows &wins=skipcache[dir];
	pathconcat file(dir,libreviewskipsname);
	if(FILE *fp=fopen(file.data(),"r")) {
		char line[128];
		while(fgets(line,sizeof(line),fp)) {
			unsigned int at,from,to;
			int count;
			if(sscanf(line,"%u,%u,%u,%d",&at,&from,&to,&count)==4&&from<=to) //the header does not parse
				wins.push_back({from,to});
			}
		fclose(fp);
		}
	return wins;
	}
static skipwindows windowsof(const SensorGlucoseData *sens) {
	std::lock_guard<std::mutex> lock(skipmutex);
	return cachedwindows(sens);
	}
static bool inwindow(const skipwindows &wins,const uint32_t tim) {
	for(const auto &w:wins)
		if(tim>=w.from&&tim<=w.to)
			return true;
	return false;
	}
/* Every history value LibreView accepted, as sent: a line time,mgdL,kind of
 * libreview-sent.csv in the sensor directory (kind as in shownvalue). The
 * Viewer's LibreView view takes the values from here, so a later calibration
 * does not change what it shows. Values sent before this log existed were the
 * raw history values. Additive only: a failure to write never stops the upload. */
extern const char libreviewsentname[];
const char libreviewsentname[]="libreview-sent.csv";
struct sentvalue {
	const SensorGlucoseData *sens;
	uint32_t time;
	int mgdL;
	char kind;
	};
static void logvalues(const std::vector<sentvalue> &sent,const char *name) {
	const SensorGlucoseData *was=nullptr;
	int fd=-1;
	for(const auto &val:sent) {
		if(val.sens!=was) {
			if(fd>=0)
				close(fd);
			was=val.sens;
			pathconcat file(val.sens->getsensordir(),name);
			fd=open(file.data(),O_APPEND|O_CREAT|O_WRONLY,S_IRUSR|S_IWUSR);
			struct stat st;
			if(fd>=0&&!fstat(fd,&st)&&st.st_size==0) {
				static constexpr const char header[]="time,mgdL,kind\n";
				write(fd,header,sizeof(header)-1);
				}
			}
		if(fd<0)
			continue;
		char line[48];
		const int len=snprintf(line,sizeof(line),"%u,%d,%c\n",val.time,val.mgdL,val.kind);
		if(len>0&&len<(int)sizeof(line))
			write(fd,line,len);
		}
	if(fd>=0)
		close(fd);
	}
static void logsent(const std::vector<sentvalue> &sent) {
	logvalues(sent,libreviewsentname);
	}
/* Every history value a skip window kept from LibreView, as it would have been
 * sent: a line time,mgdL,kind of libreview-skipped.csv in the sensor directory,
 * readable via /x/libreview-skipped, so the Viewer can show what was left out.
 * allhistory visits the values of a window on every upload until a later value
 * is sent; skippedlogged keeps each value from being logged twice. Written after
 * a successful upload, like libreview-sent.csv. Additive only. */
extern const char libreviewskippedname[];
const char libreviewskippedname[]="libreview-skipped.csv";
static std::mutex skippedmutex;
static std::map<std::string,uint32_t> skippedlogged; //sensor directory -> newest logged time
static uint32_t &newestskipped(const SensorGlucoseData *sens) { //with skippedmutex held
	const std::string &dir=sens->getsensordir();
	if(auto found=skippedlogged.find(dir);found!=skippedlogged.end())
		return found->second;
	uint32_t newest=0;
	pathconcat file(dir,libreviewskippedname);
	if(FILE *fp=fopen(file.data(),"r")) {
		char line[64];
		unsigned tim;
		int mgdL;
		char kind;
		while(fgets(line,sizeof(line),fp))
			if(sscanf(line,"%u,%d,%c",&tim,&mgdL,&kind)==3&&tim>newest) //the header does not parse
				newest=tim;
		fclose(fp);
		}
	return skippedlogged[dir]=newest;
	}
static void logskipped(const std::vector<sentvalue> &skipped) {
	if(skipped.empty())
		return;
	std::lock_guard<std::mutex> lock(skippedmutex);
	std::vector<sentvalue> fresh;
	for(const auto &val:skipped)
		if(val.time>newestskipped(val.sens))
			fresh.push_back(val);
	logvalues(fresh,libreviewskippedname);
	for(const auto &val:fresh) {
		uint32_t &newest=newestskipped(val.sens);
		if(val.time>newest)
			newest=val.time;
		}
	}
int allhistory(SensorGlucoseData *sens,char *buf,uint32_t *lasttime,int *nextnum,std::vector<sentvalue> &sent,std::vector<sentvalue> &skippedvals) { //TODO remember endpos and set notsend=endpos+1
	const int endpos=sens->getinfo()->lastHistoricLifeCountReceivedPos;
	const int notsend=sens->getinfo()->libreviewnotsend;
	LIBRELOGGER("lastHistoricLifeCountReceivedPos=%d libreviewnotsend=%d\n",endpos, notsend);
	if(endpos<notsend)
		return 0;
	int pos=0;
	int64_t histor=libreviewSensorNameID(sens);
	int iter=notsend;
	for(;iter<=endpos;iter++) {
		const Glucose *gl=sens->getglucose(iter);
		if(gl->valid()&&gl->gettime()>*lasttime)
			break;

		}
	const uint32_t settledbefore=primarysensor::lastepochfrom();
	const char *sensname=sens->sensorname()->data();
	const skipwindows skipped=windowsof(sens);
	for(;iter<=endpos;iter++) {
		const Glucose *gl=sens->getglucose(iter);
		if(gl->valid()) {
			if(inwindow(skipped,gl->gettime())) { //skipped by the user: consumed without upload
				if(primarysensor::allowedat(sensname,gl->gettime())) { //would have been sent
					const shownvalue shown=historyshown(sens,gl);
					skippedvals.push_back({sens,gl->gettime(),shown.mgdL,shown.kind});
					}
				continue;
				}
			//per-value primary routing: LibreView receives one continuous primary
			//series; values outside this sensor's own tenure (e.g. warm-up of a
			//parallel sensor) are never uploaded, also not later
			if(!primarysensor::allowedat(sensname,gl->gettime())) {
				if(gl->gettime()>=settledbefore)
					break; //attribution not final yet: retry next round instead of sealing it via libreviewnotsend
				continue; //finally outside every tenure: consumed without upload
				}
			const shownvalue shown=historyshown(sens,gl);
			pos+=histel3_2str(gl,histor,buf+pos,shown.mgdL);
			sent.push_back({sens,gl->gettime(),shown.mgdL,shown.kind});
			*lasttime=gl->gettime();
			buf[pos++]=',';
			}
		}
	if(pos)
		*nextnum=iter;
	return pos;
	}
static constexpr const std::string_view beforeUserToken=R"(],
      "unscheduledContinuousGlucoseEntries": []
    }
  },
  "UserToken": ")";
static constexpr const std::string_view  afterUserToken=R"(",
  "Domain": "Libreview",
  "GatewayType": "FSLibreLink3.Android"
}
)";

bool notsendall2(const int index) {
	return index>=settings->data()->startlibreview;
	}
extern Sensoren *sensors;
bool sendnumbers3() {
	return settings->data()->sendnumbers&&settings->data()->libre3nums;
	}
//first sensor index the Libre 3 upload starts from
static int libre3uploadstart(const int primaryind) {
	int startsensor=settings->data()->startlibre3view;
	if(primaryind>=0&&primaryind<startsensor) {
		//a switch-back to a lower-index sensor must re-enter the upload range,
		//otherwise its new tenure would never reach LibreView
		SensorGlucoseData *prim=sensors->getSensorData(primaryind);
		if(prim&&prim->isLibre3())
			startsensor=primaryind;
		}
	return startsensor;
	}
bool sendlibre3viewdata(bool hasnewcurrent,uint32_t nu) {
	const int primaryind=primarysensor::index();
	int startsensor=libre3uploadstart(primaryind);
	int lastsensor=sensors->last();
	int inhistory=0;
	if(lastsensor<startsensor)	{
		LIBRELOGGER("sendlibre3viewdata: lastsensor(%d)<startsensor(%d)\n",lastsensor,startsensor);
		if(!sendnumbers3())
			return true;
		}
	for(;startsensor<=lastsensor;startsensor++) {
		SensorGlucoseData *sensdata=sensors->getSensorData(startsensor);
		if(sensdata->isLibre3()) 
			break;
		else {
         if(sensdata->isLibre()) {
            if(notsendall2(startsensor)) {
               settings->data()->haslibre2=true; 
               } 
              }
			}
		}
	
	int lastlibre3=-1;
	const uint32_t fromtime=settings->data()->startlibretime;
	const uint32_t oldtimer=(fromtime?fromtime:nu)-day15secs;
#ifndef NOLOG
	const time_t tim=oldtimer;
	LIBRELOGGER("Start sendlibre3viewdata startlibre3view=%d lastsensor=%d from=%s",startsensor,lastsensor,ctime(&tim));
#endif
    int usedsensors=0;
	for(int i=startsensor;i<=lastsensor;i++) {
		SensorGlucoseData *sensdata=sensors->getSensorData(i);
		if(sensdata->isLibre3()) {
			auto add=(sensdata->getScanendhistory()-sensdata->getinfo()->libreviewnotsend);
			lastlibre3=i;
			if(add<=0) {
				if(sensdata->getstarttime()<oldtimer) {
					settings->data()->startlibre3view=i+1;
					sensdata->getinfo()->libreviewsendall=true;
					lastlibre3=-1;
					}
				}
			else  {
                ++usedsensors;
				inhistory+=add;
                if(usedsensors>=4) {
                    lastsensor=i; 
                    LIBRELOGGER("sendlibre3viewdata 4 sensors is enough lastsensor=%d\n",i);
                    break;
                    }
				}
			}
		else {
         if(sensdata->isLibre()) {
            if(notsendall2(i)) {
               settings->data()->haslibre2=true; 
               } 
            }
         }
		}
	if(startsensor>lastlibre3) {
		settings->data()->haslibre3= sendnumbers3();
		if(!settings->data()->haslibre3)
			return true;
		}
#ifdef LIBRENUMBERS
Numbers<libre3> numbers; //TODO: test on Libre3nums?
int bytesnumbers=numbers.spaceneeded();
LIBRELOGGER("numbers.spaceneeded()=%d\n",bytesnumbers);

#else
constexpr const int  bytesnumbers=0;
#endif
	lastsensor=lastlibre3;
LIBRELOGGER("startsensor=%d lastsensor=%d\n",startsensor,lastsensor);
SensorGlucoseData *lastsensdata=(lastsensor<0)?nullptr:sensors->getSensorData(lastsensor); //TODO later?
if(lastsensor>=0&&primaryind>=0&&primaryind!=lastsensor) {
	//current glucose and sensorstart report the PRIMARY sensor, so a parallel
	//warm-up sensor at a higher index cannot black out current-value reporting
	SensorGlucoseData *prim=sensors->getSensorData(primaryind);
	if(prim&&prim->isLibre3())
		lastsensdata=prim;
	}

	if(bytesnumbers==0&&inhistory<=0) {
		if(!hasnewcurrent)
			return true;
		}
if(lastsensor>=0) {
	if(!putwhenneeded(true,lastsensdata)) 
		return false;
	}
int incurrent=1;
constexpr int onecurrentsize=420;
constexpr int onehistorysize=342;
const int usertokenlen= settings->data()->tokensize3;

constexpr int restsize=2300;

int totalsize= bytesnumbers+restsize+usertokenlen+incurrent*onecurrentsize+inhistory*onehistorysize+1;

LIBRELOGGER("inhistory=%d incurrent=%d totalsize=%d\n",inhistory,incurrent,totalsize);
char *buf= new(std::nothrow)  char[totalsize];
if(!buf) {
	LIBRELOGAR("libreview3: new failed");
	return false;
	}
std::unique_ptr<char[]> deleter(buf);

char *uitptr=buf;
addarray(startheader);
addstrview(uitptr,settings->getunitlabel());
addarray(afterunit);
addstrview(uitptr,localestr);
addarray(afterlang);
uitptr+=sprintf(uitptr,"%d",(int)round(settings->targetlow()/10.0));
addarray(afterlowtarget);
uitptr+=sprintf(uitptr,"%d",(int)round(settings->targethigh()/10.0));
addarray(afterhightarget);
uitptr+=sprintf(uitptr,"%d",hour24clock?24:12);
addarray(afterhours);
int mil=getmmsec();
uitptr+=Tdatestringlocal(nu,mil,uitptr);
addarray(aftertimestamp);
addstrview(uitptr,dMODEL);
addarray(afterhardware);
addstrview(uitptr,dMANUFACTURER);
addarray(afterhardname);
//addstrview(uitptr,dRELEASE);
addint(uitptr,SDK_INT);
addarray(afterosversion);
const std::array<char,36> &deviceID=settings->data()->libre3viewDeviceID;
addstrcont(uitptr,deviceID);
addarray(afteridentifier);
constexpr const char newline[]="\n     ";
int laststreamsend;
bool viewed=false;
int wrotecurrent=(hasnewcurrent||inhistory>0)?sendallcurrent(nu,lastsensdata,uitptr,&laststreamsend,viewed):0;
if(wrotecurrent>0) {
	uitptr+=wrotecurrent;
	addarray(newline);
	}
addarray(afterentries);
int wrotefood=numbers.writeallfood(uitptr);
if(wrotefood>0) {
	uitptr+=wrotefood;
	addarray(newline);
	}
addarray(afterFoodentries);

const int notelen=numbers.writeallnotes(uitptr);
uitptr+=notelen;

int addsensorlen;
if(wrotecurrent>0) {
	addsensorlen=addsensorstart(uitptr,nu,mil,lastsensdata);
	uitptr+=addsensorlen;
	}
else
	addsensorlen=0;
if(addsensorlen>0)  {
	addarray(newline);
	}
else {
	if(notelen>0)  {
        --uitptr;
          addarray(newline);
          }
	}
addarray(aftergeneric);
int wroteinsulin=numbers.writeallinsulin(uitptr);
if(wroteinsulin>0) {
	uitptr+=wroteinsulin;
	addarray(newline);
	}
addarray(afterinsulin);
uint32_t lasthisttime=0;
int nextnum=0,lastwrote=-1;
std::vector<sentvalue> sent,skippedvals;
if(inhistory>0) {
	sent.reserve(inhistory);
	for(int i=startsensor;i<=lastsensor;i++) {
		SensorGlucoseData *sens=sensors->getSensorData(i);
		if(sens->isLibre3()) {
			int wrote=allhistory(sens,uitptr,&lasthisttime,&nextnum,sent,skippedvals);
			if(wrote) {
				uitptr+=wrote;
				lastwrote=i;
				}
			}
		}
	if(uitptr[-1]==',') {
		--uitptr;
		addarray(newline);
		lasthisttime+=5*60;
		}
	}
addstrview(uitptr,beforeUserToken);
memcpy(uitptr, settings->data()->libreviewUserToken3,usertokenlen);
uitptr+=usertokenlen;
addstrview(uitptr,afterUserToken);
int uitlen=uitptr-buf;
LIBRELOGGER("END sendlibre3viewdata uitlen=%d\n",uitlen);
buf[uitlen]='\n';
LIBRElogwriter(buf,uitlen+1);
int nextsensor=(wrotecurrent>0)?lastsensor:lastwrote;
if(nextsensor<0) {
	LIBRELOGAR("nextsensor<0");
	if(!numbers.didsend())
		return true;
	}
#ifndef NOREALSEND
bool datasend=libresendmeasurements(true,buf,uitlen);
if(datasend) {
	LIBRELOGAR("libresendmeasurements libre3 success");
	logsent(sent);
	logskipped(skippedvals);
	numbers.onSuccess();
//	int nextsensor=(wrotecurrent>0)?lastsensor:lastwrote;
	if(nextsensor>=0) {
		settings->data()->startlibre3view=nextsensor;
		if(lastwrote>=0) {
			SensorGlucoseData *sens=sensors->getSensorData(lastwrote);
			sens->getinfo()->libreviewnotsend=nextnum;
			}
		if(wrotecurrent>0) {
#ifdef NOTALLVIES
			extern time_t nexttimeviewed;
			extern int betweenviews;
			if(viewed) {
					nexttimeviewed=nu+betweenviews;
					}
#endif
			lastsensdata->getinfo()->libreviewScan=laststreamsend+1;
			lastsensdata->getinfo()->sendsensorstart=true;
			}
		}
	return true;
	} 
LIBRELOGAR("libresendmeasurements libre3 failed");
#else
LIBRELOGAR("libresendmeasurements libre3 NOREALSEND");
#endif
return false;
	}

/* LibreView pause. Switching "send to LibreView" off only pauses the upload:
 * every Libre 3 sensor keeps the position of its next history value to send
 * (libreviewnotsend), so switching on again uploads everything held back,
 * e.g. the values of a sensor that read too low. On resuming, the user can
 * skip a time window instead (skipwindow above). Libre 2 sensors are not
 * handled. Stored glucose, notes, routing epochs and the sensor registration
 * at LibreView stay as they are. */
struct libre3backlog {
	uint32_t first=0,last=0;
	int count=0;
	void add(const libre3backlog &other) {
		if(!other.count)
			return;
		if(!count||other.first<first)
			first=other.first;
		if(other.last>last)
			last=other.last;
		count+=other.count;
		}
	};
//history positions up to now, including gaps a later backfill may fill
static int libre3historyend(const SensorGlucoseData *sens) {
	return std::max<int>(sens->getinfo()->lastHistoricLifeCountReceivedPos+1,sens->getScanendhistory());
	}
static bool hasupload3(const SensorGlucoseData *sens) {
	return sens&&sens->isLibre3()&&!sens->getinfo()->libreviewsendall;
	}
//visits the values of one sensor the upload would still send
template<typename Visit> static void forpending(SensorGlucoseData *sens,Visit visit) {
	const skipwindows skipped=windowsof(sens);
	const char *sensname=sens->sensorname()->data();
	const int end=libre3historyend(sens);
	for(int iter=sens->getinfo()->libreviewnotsend;iter<end;iter++) {
		const Glucose *gl=sens->getglucose(iter);
		if(!gl->valid())
			continue;
		const uint32_t tim=gl->gettime();
		if(!primarysensor::allowedat(sensname,tim)||inwindow(skipped,tim)) //never uploaded anyway
			continue;
		visit(tim,gl);
		}
	}
//values of one sensor the upload would still send, within [from,to]
static libre3backlog sensorbacklog(SensorGlucoseData *sens,const uint32_t from=0,const uint32_t to=UINT32_MAX) {
	libre3backlog back;
	forpending(sens,[&back,from,to](const uint32_t tim,const Glucose *) {
		if(tim<from||tim>to)
			return;
		if(!back.count||tim<back.first)
			back.first=tim;
		if(tim>back.last)
			back.last=tim;
		++back.count;
		});
	return back;
	}
static libre3backlog getlibre3backlog() {
	libre3backlog back;
	const int lastsensor=sensors->last();
	for(int i=libre3uploadstart(primarysensor::index());i<=lastsensor;i++) {
		SensorGlucoseData *sens=sensors->getSensorData(i);
		if(hasupload3(sens))
			back.add(sensorbacklog(sens));
		}
	return back;
	}
//for /x/libreview-state (watchserver.cpp)
bool libreviewbacklog(uint32_t &first,uint32_t &last,int &count) {
	const libre3backlog back=sensors?getlibre3backlog():libre3backlog{};
	first=back.first;
	last=back.last;
	count=back.count;
	return back.count>0;
	}
//the sensor has or still gets values at or after from
static bool reaches(SensorGlucoseData *sens,const uint32_t from) {
	if(const int polls=sens->pollcount();polls>0&&sens->beginpolls()[polls-1].gettime()>=from)
		return true;
	for(int iter=libre3historyend(sens)-1,stop=std::max(0,iter-12);iter>=stop;iter--) {
		const Glucose *gl=sens->getglucose(iter);
		if(gl->valid())
			return gl->gettime()>=from;
		}
	return false;
	}
//Additive only: a failure to write the file never stops the skip.
static void logskip(SensorGlucoseData *sens,const uint32_t nu,const uint32_t from,const uint32_t to,const int count) {
	std::lock_guard<std::mutex> lock(skipmutex);
	cachedwindows(sens).push_back({from,to});
	pathconcat file(sens->getsensordir(),libreviewskipsname);
	const int fd=open(file.data(),O_APPEND|O_CREAT|O_WRONLY,S_IRUSR|S_IWUSR);
	if(fd<0)
		return;
	struct stat st;
	if(!fstat(fd,&st)&&st.st_size==0) {
		static constexpr const char header[]="skippedAt,firstTime,lastTime,count\n";
		write(fd,header,sizeof(header)-1);
		}
	char line[64];
	const int len=snprintf(line,sizeof(line),"%u,%u,%u,%d\n",nu,from,to,count);
	if(len>0&&len<(int)sizeof(line))
		write(fd,line,len);
	close(fd);
	}
//skips the window [from,to] of every Libre 3 sensor that has or gets values in it; to is at most now
static int skiplibre3window(uint32_t from,uint32_t to) {
	const uint32_t nu=time(nullptr);
	if(to>nu)
		to=nu;
	if(from>to)
		from=to;
	int known=0;
	const int lastsensor=sensors->last();
	for(int i=libre3uploadstart(primarysensor::index());i<=lastsensor;i++) {
		SensorGlucoseData *sens=sensors->getSensorData(i);
		if(!hasupload3(sens)||!reaches(sens,from))
			continue;
		const int count=sensorbacklog(sens,from,to).count; //known now, later ones are skipped as well
		logskip(sens,nu,from,to,count);
		known+=count;
		auto *info=sens->getinfo();
		const int polls=sens->pollcount(); //the current value goes as well when it lies in the window (window up to now)
		if(polls>info->libreviewScan&&sens->beginpolls()[polls-1].gettime()<=to)
			info->libreviewScan=polls;
		}
	LIBRELOGGER("skiplibre3window %u-%u at %u: %d values known now\n",from,to,nu,known);
	return known;
	}
#include "fromjava.h"
//history values LibreView has not received yet, {time,mg/dL,...} in time order; null if none
extern "C" JNIEXPORT jlongArray JNICALL fromjava(libreviewPending)(JNIEnv *env, jclass cl) {
	if(!sensors)
		return nullptr;
	std::vector<std::pair<uint32_t,int>> values;
	const int lastsensor=sensors->last();
	for(int i=libre3uploadstart(primarysensor::index());i<=lastsensor;i++) {
		SensorGlucoseData *sens=sensors->getSensorData(i);
		if(hasupload3(sens))
			forpending(sens,[&values,sens](const uint32_t tim,const Glucose *gl) {
				values.emplace_back(tim,historyshown(sens,gl).mgdL); //as the upload would send it
				});
		}
	if(values.empty())
		return nullptr;
	std::sort(values.begin(),values.end());
	std::vector<jlong> uit;
	uit.reserve(values.size()*2);
	for(const auto &[tim,mgdL]:values) {
		uit.push_back(tim);
		uit.push_back(mgdL);
		}
	jlongArray juit=env->NewLongArray(uit.size());
	env->SetLongArrayRegion(juit,0,uit.size(),uit.data());
	return juit;
	}
//skips from the given time up to to (0: up to now), also the values the sensor delivers later
extern "C" JNIEXPORT jint JNICALL fromjava(libreviewSkipWindow)(JNIEnv *env, jclass cl,jlong from,jlong to) {
	if(!sensors||from<=0)
		return 0;
	return skiplibre3window((uint32_t)from,to>0?(uint32_t)to:UINT32_MAX);
	}
//the newest value as LibreView would get it now: {time,mg/dL,kind} (kind as in shownvalue); null if none
extern std::pair<const SensorGlucoseData *,int> getlaststream(const uint32_t nu);
extern "C" JNIEXPORT jlongArray JNICALL fromjava(libreviewShownNow)(JNIEnv *env, jclass cl) {
	if(!sensors)
		return nullptr;
	const auto [hist,_]=getlaststream(time(nullptr));
	if(!hist)
		return nullptr;
	const ScanData *poll=primarysensor::lastallowedstream(hist);
	if(!poll||!poll->valid(0))
		return nullptr;
	const shownvalue shown=streamshown(hist,poll);
	const jlong uit[3]{(jlong)poll->gettime(),shown.mgdL,shown.kind};
	jlongArray juit=env->NewLongArray(3);
	env->SetLongArrayRegion(juit,0,3,uit);
	return juit;
	}
#ifdef MAIN
struct LibreHistEl {
	uint32_t ti;
	uint16_t mgdL;
	uint16_t id;
	};

int main() {
//Sensorid        nr      UnixTime        YYYY-mm-dd-HH:MM:SS     TZ      Min     mg/dL

//XX09ECXALLU     28      1666086031      2022-10-18-11:40:31     2       135     90
std::string sens="09ECXALLU";
int64_t histor=libreviewHistor3(&sens);
char buf[1024];
LibreHistEl el{1666086031,90,135};
const  char *endstr=libre3histel(&el,histor,buf);
puts(buf);
}
#endif
#endif

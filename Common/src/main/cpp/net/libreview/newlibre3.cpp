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
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "sensoren.hpp"
#include "settings/settings.hpp"
#include "SensorGlucoseData.hpp"
#include "share/serial.hpp"
#include "primarysensor.hpp"
#include "libreview.hpp"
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
static int histel3_2str(const Glucose *el,const int64_t histor,char *buf) {
	char gmttime[25+EXTRATIME];
	auto tim=el->gettime();
	int mil=getmmsec();
	TdatestringGMT(tim,mil,gmttime);
	char timestr[30+EXTRATIME];
	Tdatestringlocal(tim,mil,timestr);
	return historyformat(buf,gmttime,mkhistrecord(histor,el->getid()),timestr,(float)el->getmgdL());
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
static int addcurrent(char *buf,int64_t histor,const ScanData *el,bool &viewed) {
	char gmttime[25+EXTRATIME];
	auto tim=el->gettime();
	int mil=getmmsec();
	TdatestringGMT(tim,mil,gmttime);
	char timestr[30+EXTRATIME];
	Tdatestringlocal(tim,mil,timestr);
	int64_t recordnum=mkhistrecord(histor,el->getid());
	viewed=getisviewed(tim) ;
	const char *isviewed=viewed?"true":"false";
	return sprintf(buf,onecurrent, trendName[el->tr],isviewed,gmttime,recordnum,timestr,(float)el->getmgdL());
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
			int wrote=addcurrent(buf,histor,el,viewed);
			return wrote;
			}
		}
	return 0;
	}
int allhistory(SensorGlucoseData *sens,char *buf,uint32_t *lasttime,int *nextnum) { //TODO remember endpos and set notsend=endpos+1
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
	for(;iter<=endpos;iter++) {
		const Glucose *gl=sens->getglucose(iter);
		if(gl->valid()) {
			//per-value primary routing: LibreView receives one continuous primary
			//series; values outside this sensor's own tenure (e.g. warm-up of a
			//parallel sensor) are never uploaded, also not later
			if(!primarysensor::allowedat(sensname,gl->gettime())) {
				if(gl->gettime()>=settledbefore)
					break; //attribution not final yet: retry next round instead of sealing it via libreviewnotsend
				continue; //finally outside every tenure: consumed without upload
				}
			pos+=histel3_2str(gl,histor,buf+pos);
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
if(inhistory>0) { 
	for(int i=startsensor;i<=lastsensor;i++) {
		SensorGlucoseData *sens=sensors->getSensorData(i);
		if(sens->isLibre3()) {
			int wrote=allhistory(sens,uitptr,&lasthisttime,&nextnum);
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
 * skip that backlog instead. Libre 2 sensors are not handled. Stored glucose,
 * notes, routing epochs and the sensor registration at LibreView stay as they
 * are; "Change start" can move the positions back again. */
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
//values of one sensor the upload would still send
static libre3backlog sensorbacklog(SensorGlucoseData *sens) {
	libre3backlog back;
	const char *sensname=sens->sensorname()->data();
	const int end=libre3historyend(sens);
	for(int iter=sens->getinfo()->libreviewnotsend;iter<end;iter++) {
		const Glucose *gl=sens->getglucose(iter);
		if(!gl->valid())
			continue;
		const uint32_t tim=gl->gettime();
		if(!primarysensor::allowedat(sensname,tim)) //never uploaded anyway
			continue;
		if(!back.count||tim<back.first)
			back.first=tim;
		if(tim>back.last)
			back.last=tim;
		++back.count;
		}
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
/* Once the position has moved, nothing tells skipped values from uploaded
 * ones, so every skip is appended to this file in the sensor directory; the
 * Viewer's LibreView view leaves these values out. Additive only: a failure
 * here never stops the skip. */
extern const char libreviewskipsname[];
const char libreviewskipsname[]="libreview-skips.csv";
static void logskip(SensorGlucoseData *sens,const libre3backlog &back,const uint32_t nu) {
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
	const int len=snprintf(line,sizeof(line),"%u,%u,%u,%d\n",nu,back.first,back.last,back.count);
	if(len>0&&len<(int)sizeof(line))
		write(fd,line,len);
	close(fd);
	}
static int skiplibre3backlog() {
	int skipped=0;
	const uint32_t nu=time(nullptr);
	const int lastsensor=sensors->last();
	for(int i=libre3uploadstart(primarysensor::index());i<=lastsensor;i++) {
		SensorGlucoseData *sens=sensors->getSensorData(i);
		if(!hasupload3(sens))
			continue;
		if(const libre3backlog back=sensorbacklog(sens);back.count)
			logskip(sens,back,nu);
		auto *info=sens->getinfo();
		const int end=libre3historyend(sens);
		if(end>info->libreviewnotsend) {
			skipped+=end-info->libreviewnotsend;
			info->libreviewnotsend=end; //consumed without upload
			}
		const int polls=sens->pollcount(); //the current value waiting to be sent goes as well
		if(polls>info->libreviewScan)
			info->libreviewScan=polls;
		}
	LIBRELOGGER("skiplibre3backlog skipped %d history positions\n",skipped);
	return skipped;
	}
#include "fromjava.h"
//{first,last,count} of the Libre 3 history values LibreView has not received yet; null if none
extern "C" JNIEXPORT jlongArray JNICALL fromjava(libreviewBacklog)(JNIEnv *env, jclass cl) {
	if(!sensors)
		return nullptr;
	const libre3backlog back=getlibre3backlog();
	if(!back.count)
		return nullptr;
	const jlong uit[3]={back.first,back.last,back.count};
	jlongArray juit=env->NewLongArray(3);
	env->SetLongArrayRegion(juit,0,3,uit);
	return juit;
	}
extern "C" JNIEXPORT jint JNICALL fromjava(libreviewSkipBacklog)(JNIEnv *env, jclass cl) {
	if(!sensors)
		return 0;
	return skiplibre3backlog();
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

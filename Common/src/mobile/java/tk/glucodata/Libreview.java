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
/*      Fri Jan 27 15:32:11 CET 2023                                                 */


package tk.glucodata;

import android.app.Activity;
import androidx.appcompat.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.os.Build;
import android.text.InputType;
import android.text.method.PasswordTransformationMethod;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.Space;
import android.widget.Toast;

import com.google.android.gms.security.ProviderInstaller;

import org.json.JSONException;
import org.json.JSONObject;


import java.io.BufferedOutputStream;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.text.DateFormat;
import java.util.Calendar;
import java.util.Locale;
import java.util.UUID;

import androidx.annotation.Keep;
import tk.glucodata.settings.LibreNumbers;

import static tk.glucodata.Log.doLog;
import static tk.glucodata.NightPost.readJSONObject;
import static android.view.View.GONE;
import static android.view.View.INVISIBLE;
import static android.view.View.VISIBLE;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;
import static java.net.HttpURLConnection.HTTP_OK;
import static tk.glucodata.Backup.getedit;
import static tk.glucodata.Log.stackline;
import static tk.glucodata.Natives.getlibreDeviceID;
import static tk.glucodata.Natives.getlibrebaseurl;
import static tk.glucodata.Natives.getlibreemail;
import static tk.glucodata.Natives.getlibrepass;
import static tk.glucodata.Natives.getnewYuApiKey;
import static tk.glucodata.Natives.getuselibreview;
import static tk.glucodata.Natives.savelibrerubbish;
import static tk.glucodata.Natives.setlibreAccountID;
import static tk.glucodata.Natives.setlibrebaseurl;
import static tk.glucodata.Natives.setlibreemail;
import static tk.glucodata.Natives.setlibrepass;
import static tk.glucodata.Natives.setnewYuApiKey;
import static tk.glucodata.Natives.setuselibreview;
import static tk.glucodata.Natives.wakelibreview;
import static tk.glucodata.RingTones.EnableControls;
import static tk.glucodata.bluediag.datestr;
import static tk.glucodata.help.help;
import static tk.glucodata.settings.Settings.editoptions;
import static tk.glucodata.settings.Settings.removeContentView;
import static tk.glucodata.util.getbutton;
import static tk.glucodata.util.getcheckbox;
import static tk.glucodata.util.getlabel;
import static tk.glucodata.NightPost.getstring;
import static tk.glucodata.NightPost.nothing;
import static tk.glucodata.NightPost.success;
import static tk.glucodata.util.getlocale;

public class Libreview  {
   private static final String LOG_ID="Libreview";
private static String getputtext(String sensorid,String usertoken,String gateway) {
 return "{\"DomainData\":\"{\\\"activeSensor\\\":\\\""+sensorid+"\\\"}\",\"UserToken\":\""+usertoken +"\",\"Domain\":\"Libreview\",\"GatewayType\":\""+gateway+"\"}";
 }


   /*
private static int getalldata(HttpURLConnection urlConnection,byte[] buf) throws IOException {
   try(InputStream in = urlConnection.getInputStream()) {
      int off=0,len;
      while((len=in.read(buf,off,alllen-off))>0) {
         off+=len;
         }
      return off;
      }
   finally {
      urlConnection.disconnect();
      }

   }
static JSONObject  readJSONObject(HttpURLConnection urlConnection)  throws IOException, JSONException {
   byte[] buf=new byte[10*4096];
   int len=getalldata(urlConnection,buf);
   String ant=new String(getSlice(buf, 0, len));
   {if(doLog) {Log.i(LOG_ID,"readJSONObject len="len+" "+ant);};};
    return new JSONObject(ant);
   }*/

private static String librestatus=nothing;

/*
 * Keep retrying failures that can reasonably disappear when connectivity returns,
 * but stop LibreView uploads after a permanent rejection or a local/configuration
 * error.  postmeasurements() uses lastFailurePermanent to propagate the result of
 * authentication/configuration recovery without changing their public JNI API.
 */
private static boolean lastFailurePermanent=false;

private static boolean retryableResponseCode(final int code) {
   return code==408 || code==425 || code==429 || code>=500;
   }

private static boolean temporaryNetworkProblem(Throwable th) {
   boolean ioFailure=false;
   while(th!=null) {
      if(th instanceof java.net.MalformedURLException ||
            th instanceof java.net.ProtocolException)
         return false;
      if(th instanceof IOException)
         ioFailure=true;
      th=th.getCause();
      }
   return ioFailure;
   }

private static boolean libreFailure(final String status,final boolean permanent) {
   lastFailurePermanent=permanent;
   librestatus=status;
   Log.e(LOG_ID,status);
   return false;
   }

private static boolean libreFailure(final String status,final Throwable th) {
   return libreFailure(status,!temporaryNetworkProblem(th));
   }

private static boolean stopLibreviewUploads(final String status) {
   lastFailurePermanent=true;
   librestatus=status+"; LibreView upload disabled";
   Log.e(LOG_ID,librestatus);
   setuselibreview(false);
   return false;
   }

@Keep
static boolean putsensor(boolean libre3,byte[] textbytes) {
   if(librestatus==nothing||librestatus==success)
      librestatus=datestr(System.currentTimeMillis())+" start putsensor";
   try {
   for(int i=0;i<3;i++) {
      final String gateway=getlibregateway(libre3);
      final String baseurl=getlibrebaseurl(libre3);
      URL url = new URL(baseurl+"/api/nisperson");
      HttpURLConnection urlConnection = (HttpURLConnection) url.openConnection();
      urlConnection.setDoOutput(true);
          urlConnection.setRequestMethod("PUT");
      urlConnection.setRequestProperty("Content-Type","application/json; charset=UTF-8");
      String usertoken=Natives.getlibreUserToken(libre3);
      urlConnection.setRequestProperty( "Content-Length", Integer.toString( textbytes.length ));
      OutputStream outputPost = new BufferedOutputStream(urlConnection.getOutputStream());
      outputPost.write(textbytes);
      outputPost.flush();
      outputPost.close();
       JSONObject object = readJSONObject(urlConnection);
      final int status=object.getInt("status");
      if(status!=0) {
         String reason=object.getString("reason");
         if(status==20) {
            if(reason.contains("wrongDeviceInToken")) {
               switch(i) {
                  case 0:{
                  if(!postgetauth(libre3)) {
                     if(!libreconfig(libre3,false))
                        return false;
                     i=1;
                        }
                     };break;
                    case 1: {
                     if(!libreconfig(libre3,false))
                        return false;
                     };break;
                  default: {
                     librestatus="putsensor  reason="+reason;
                     return false;
                     }

                  }
               continue;
               }
            }

         librestatus="putsensor: status="+status+(reason==null?"":(" reason="+reason));
         }
      return status==0;
        }
   return false;
      }  
   catch(Throwable th) {
      librestatus="putsensor "+ stackline(th);
      Log.e(LOG_ID,librestatus);
      return false;
      }
   }
static String getlibregateway(boolean libre3) {
   if(libre3)
      return "FSLibreLink3.Android";
   return "FSLibreLink.Android";
   }
static private boolean gettermversion(String lang) {
   try {
      if(termsofuseversionurl==null) {
            {if(doLog) {Log.d(LOG_ID, "termsofuseversionurl==null");};};
            return false;
         }
      String rep=termsofuseversionurl.replace("<locale>",lang);

      URL url = new URL(rep);
      HttpURLConnection  urlConnection = (HttpURLConnection) url.openConnection();
      urlConnection.setRequestMethod("GET");
      final int code=urlConnection.getResponseCode();
      if(code==HTTP_OK) {
         {if(doLog) {Log.i(LOG_ID,"gettermversion  success");};};
         return true;
         }
      else {
         Log.e(LOG_ID,"gettermversion code="+code);
         return false;
         }

      }
   catch(Throwable th) {
      Log.stack(LOG_ID,"gettermversion",th);
      return false;
      }
   }

static boolean postgetauth(boolean libre3) {
   lastFailurePermanent=false;
   String gateway=getlibregateway(libre3);
   String one= Natives.getlibreDeviceID(libre3);

   String password=getlibrepass();

   String login=getlibreemail();
   {if(doLog) {Log.i(LOG_ID,"postgetauth "+login+" "+password);};};

   var loc= Locale.getDefault();
   String language=loc.getLanguage()+'-'+loc.getCountry();
   String culture=language;
   String setdevice="false";
   while(true) {
      try {
      final String baseurl=getlibrebaseurl(libre3);
      URL url = new URL(baseurl+"/api/nisperson/getauthentication");
      HttpURLConnection urlConnection = (HttpURLConnection) url.openConnection();
      urlConnection.setRequestMethod("POST");
      urlConnection.setDoOutput(true);
      String getauthtext;
      if(libre3) {

         urlConnection.setRequestProperty("Content-Type", "application/json");
         urlConnection.setRequestProperty("Platform","Android");
         urlConnection.setRequestProperty("Version","3.3.0");
         urlConnection.setRequestProperty("Abbott-ADC-App-Platform","Android/"+((Object) Build.VERSION.RELEASE) +"/FSL3/3.3.0.9092");
         urlConnection.setRequestProperty("Accept-Language",language);
         final String newYuApiKey=getnewYuApiKey(libre3);
         urlConnection.setRequestProperty("x-api-key", newYuApiKey);
         urlConnection.setRequestProperty("x-newyu-token",""); 
         getauthtext="{\n"+
         "  \"Culture\": \""+culture+"\",\n"+
         "  \"DeviceId\": \""+one+"\",\n"+
         "  \"Password\": \""+password+"\",\n"+
         "  \"SetDevice\": "+setdevice+",\n"+
         "  \"UserName\": \""+login+"\",\n"+
         "  \"Domain\": \"Libreview\",\n"+
         "  \"GatewayType\": \""+ gateway+ "\"\n"+
         "}\n";
         }
      else {
         urlConnection.setRequestProperty("Abbott-ADC-App-Platform", "Android/"+((Object) Build.VERSION.RELEASE)+"/FSLL/2.10.1.10406");


         urlConnection.setRequestProperty("Accept-Language",language+", "+loc.getLanguage()+";q=0.8");
         urlConnection.setRequestProperty("Content-Type", "application/json; charset=utf-8");
         getauthtext="{\"Culture\":\""+culture+"\",\"DeviceId\":\""+one+"\",\"Password\":\""+password+"\",\"SetDevice\":"+setdevice+",\"UserName\":\""+login+"\",\"Domain\":\"Libreview\",\"GatewayType\":\""+ gateway+ "\""+ "}";

         }
      byte[] textbytes=getauthtext.getBytes();
      {if(doLog) {Log.i(LOG_ID,"postauth: "+getauthtext);};};
          urlConnection.setRequestProperty( "Content-Length", Integer.toString( textbytes.length ));

   //   {if(doLog) {Log.i(LOG_ID,getauthtext);};};
      OutputStream outputPost = new BufferedOutputStream(urlConnection.getOutputStream());
      outputPost.write(textbytes);
      outputPost.flush();
      outputPost.close();
      final int code=urlConnection.getResponseCode();
      
      {if(doLog) {Log.i(LOG_ID,"ResponseCode="+code);};};
      if(code==HTTP_OK) {
         JSONObject object = readJSONObject(urlConnection);
         int status=object.getInt("status");
         if(status!=0) {
            String reason=object.getString("reason");
            String poststatus="postgetauth: status="+status+" reason="+reason;
            Log.e(LOG_ID,poststatus);
            if(status==20) {
               if(reason.contains("wrongDeviceForUser")) {
                  setdevice="true";
                  continue;   
                  }
               }
            return libreFailure(poststatus,true);
            }
         {if(doLog) {Log.i(LOG_ID,"getauth Success");};};
         JSONObject result=object.getJSONObject("result");
         String usertoken=result.getString("UserToken");
         Natives.setlibreUserToken(libre3,usertoken);
         String accountid=result.getString("AccountId");
         setlibreAccountID(accountid);
         librestatus="Received AccountID";
         if(libre3) {//TODO enkel als send to libreview aanstaat?
            String DateOfBirth=result.getString("DateOfBirth");
            int dat=Integer.parseInt(DateOfBirth);
            String FirstName=result.getString("FirstName");
            String LastName=result.getString("LastName");
            String GuardianLastName=result.getString("GuardianLastName");
            String GuardianFirstName=result.getString("GuardianFirstName");
            savelibrerubbish(FirstName,LastName,dat,GuardianFirstName,GuardianLastName);
            String UiLanguage=result.getString("UiLanguage");
            gettermversion(UiLanguage);
            }
         else {
            URL url2 = new URL(baseurl+"/api/nisperson/getAccountInfo"); //IS this really needed?
            HttpURLConnection urlConnection2 = (HttpURLConnection) url2.openConnection();
            urlConnection2.setRequestMethod("POST");
            urlConnection2.setDoOutput(true);

            urlConnection2.setRequestProperty("Abbott-ADC-App-Platform", "Android/"+((Object) Build.VERSION.RELEASE)+"/FSLL/2.10.1.10406");
            urlConnection2.setRequestProperty("Accept-Language",language+", "+loc.getLanguage()+";q=0.8");
            urlConnection2.setRequestProperty("Content-Type", "application/json; charset=utf-8");
            String notneeded="{\"UserToken\":\""+usertoken+"\",\"Domain\":\"Libreview\",\"GatewayType\":\"FSLibreLink.Android\"}";
            byte[] notneedbytes=notneeded.getBytes();
            {if(doLog) {Log.i(LOG_ID,"postauth: "+notneeded);};};
                urlConnection2.setRequestProperty( "Content-Length", Integer.toString( notneedbytes.length ));
            OutputStream outputPost2 = new BufferedOutputStream(urlConnection2.getOutputStream());
            outputPost2.write(notneedbytes);
            outputPost2.flush();
            outputPost2.close();
            final int code2=urlConnection2.getResponseCode();
            {if(doLog) {Log.i(LOG_ID,"ResponseCode="+code2);};};
            if(code2!=HTTP_OK) {
                  librestatus="getAccountInfo: getResponseCode()="+code2;
                  }
            }
         return true;
         }
      else {
         return libreFailure("postgetauth: urlConnection.getResponseCode()="+code,!retryableResponseCode(code));
         }
       }
      catch(Throwable th) {
         return libreFailure("postgetauth:\t"+stackline(th),th);
         }
   }
 }
 /*
@Keep
static boolean postmeasurements(byte[] measurementdata) {
   return postmeasurements(false, measurementdata);
   }*/

static String posttime=null;
@Keep
static boolean postmeasurements(boolean libre3,byte[] measurementdata) {
   lastFailurePermanent=false;
   String nowstr=datestr(System.currentTimeMillis());
   if(librestatus==nothing||librestatus==success)
      librestatus=nowstr+" start posting";
   try {
   for(int i=0;i<3;i++) {
      final String baseurl=getlibrebaseurl(libre3);
      URL url = new URL(baseurl+"/api/measurements");
      HttpURLConnection urlConnection = (HttpURLConnection) url.openConnection();
      urlConnection.setConnectTimeout(10000);
      urlConnection.setReadTimeout(60000);
      urlConnection.setRequestMethod("POST");
      urlConnection.setDoOutput(true);
      urlConnection.setRequestProperty("Content-Type", "application/json");
          urlConnection.setRequestProperty( "Content-Length", Integer.toString( measurementdata.length ));
      if(libre3) {
         urlConnection.setRequestProperty("Platform","Android");
         urlConnection.setRequestProperty("Version","3.3.0");
         urlConnection.setRequestProperty("Abbott-ADC-App-Platform","Android/"+((Object) Build.VERSION.RELEASE) +"/FSL3/3.3.0.9092");
 
         var loc= Locale.getDefault();
         String language=loc.getLanguage()+'-'+loc.getCountry();
         urlConnection.setRequestProperty("Accept-Language",language);
         final String newYuApiKey=getnewYuApiKey(libre3);
         urlConnection.setRequestProperty("x-api-key", newYuApiKey);
         final String usertoken=Natives.getlibreUserToken(libre3);
         urlConnection.setRequestProperty("x-newyu-token",usertoken); 
         }
      OutputStream outputPost = new BufferedOutputStream(urlConnection.getOutputStream());
      outputPost.write(measurementdata);
      outputPost.flush();
      outputPost.close();
      final int code=urlConnection.getResponseCode();
      if(code==HTTP_OK) {
         JSONObject object = readJSONObject(urlConnection);
         int status=object.getInt("status");
         if(status!=0) {
            Log.e(LOG_ID,"Post with status "+status);
            String reason=object.getString("reason");
            if(status==20) {
               if(reason.contains("wrongDeviceInToken")) {
                  switch(i) {
                     case 0:{
                        if(!postgetauth(libre3)) {
                           if(lastFailurePermanent)
                              return stopLibreviewUploads(librestatus);
                           if(!libreconfig(libre3,false)) {
                              if(lastFailurePermanent)
                                 return stopLibreviewUploads(librestatus);
                              return false;
                              }
                           i=1;
                           }
                        };break;
                     case 1: {
                        if(!libreconfig(libre3,false)) {
                           if(lastFailurePermanent)
                              return stopLibreviewUploads(librestatus);
                           return false;
                           }
                        };break;
                     default: {
                        return stopLibreviewUploads("postmeasurements1 status="+status+" reason="+reason);
                        }

                     }
//                  return postmeasurements(libre3,measurementdata);
                  continue;
                  }
               }
            return stopLibreviewUploads("postmeasurements2 status="+status+" reason="+reason);
            }
         posttime=nowstr;
         librestatus=success;
         return true;
         }
      else {
         final String status="postmeasurements ResponseCode="+code;
         if(retryableResponseCode(code))
            return libreFailure(status,false);
         return stopLibreviewUploads(status);
         }
         }
      return false;
       }
   catch(Throwable th) {
      final String posterror="postmeasurements\n"+stackline(th);
      if(temporaryNetworkProblem(th))
         return libreFailure(posterror,false);
      return stopLibreviewUploads(posterror);
      }
 }
 /*TODO: where:
        try {
           ProviderInstaller.installIfNeeded(Applic.app);
        }
      catch(Throwable th) {
         librestatus= "ProviderInstaller.installIfNeeded: \n"+stackline(th);
          Log.e(LOG_ID,librestatus);
           }
*/
//   https://fsll3.freestyleserver.com/Payloads/Mobile/FFSLibre3/Android/Assets/3.3.0%2FDE.json
private static String termsofuseversionurl=null;
private static final String libre3start="https://fsll3.freestyleserver.com/Payloads/Mobile/FSLibre3/Android/Assets/3.3.0/DE.json";
private static String  libre3getconfigURL() {
   lastFailurePermanent=false;
   try {

      URL url = new URL(libre3start);
      HttpURLConnection  urlConnection = (HttpURLConnection) url.openConnection();
      urlConnection.setRequestMethod("GET");
      final int code=urlConnection.getResponseCode();
      if(code==HTTP_OK) {
         JSONObject object =  readJSONObject(urlConnection) ;
         final String conurl=object.getString( "Configuration");
         try {
            termsofuseversionurl=object.getString( "TermsOfUseVersion");
          }
          catch(Throwable th) {
            librestatus="libre3getconfigURL 1:\n"+stackline(th);
            Log.e(LOG_ID,librestatus);
            }
         finally {
            return conurl;
            } 
         }
      else {
         libreFailure("libre3getconfigURL failed code="+code,!retryableResponseCode(code));
         return null;
         }

      }
   catch(Throwable th) {
      libreFailure("libre3getconfigURL:\n"+(th==null?"Network error ":th.getMessage()),th);
      return null;
      }
   }
   /*
public static void testlibre3() { 
   String url=libre3getconfigURL();
   {if(doLog) {Log.i(LOG_ID,"libre3getconfigURL()="+(url==null?"null":url));};};
   }*/
//https://fsll.freestyleserver.com/Payloads/Mobile/Android/FSLibreLink/Config/FreeStyleLibreLink_Android_2.3_DE_config.json
@Keep
public static boolean libreconfig(boolean libre3,boolean restart){
   lastFailurePermanent=false;
   if(restart||librestatus==nothing||librestatus==success)
      librestatus=datestr(System.currentTimeMillis())+" libreconfig";
   {if(doLog) {Log.i(LOG_ID,librestatus);};};
     try {
        ProviderInstaller.installIfNeeded(Applic.app);
     }
   catch(Throwable th) {
      librestatus= "ProviderInstaller.installIfNeeded: \n"+stackline(th);
       Log.e(LOG_ID,librestatus);
        }

//   final String libre23url= "https://www.google.com";
 final  String[] urlnames= {
         "https://fsll.freestyleserver.com/Payloads/Mobile/FSLibreLink/Android/Config/FSLibreLink_Android_2.10_GB_config.json",
         "https://fsll.freestyleserver.com/Payloads/Mobile/FSLibreLink/Android/Config/FSLibreLink_Android_2.10_FR_config.json",
         "https://fsll.freestyleserver.com/Payloads/Mobile/FSLibreLink/Android/Config/FSLibreLink_Android_2.10_NL_config.json",
         "https://fsll.freestyleserver.com/Payloads/Mobile/FSLibreLink/Android/Config/FSLibreLink_Android_2.10_PL_config.json",
         "https://fsll.freestyleserver.com/Payloads/Mobile/FSLibreLink/Android/Config/FSLibreLink_Android_2.10_RU_config.json"};
//   final String libre23url= "https://fsll.freestyleserver.com/Payloads/Mobile/Android/FSLibreLink/Config/FreeStyleLibreLink_Android_2.3_DE_config.json";
final String libre210url=urlnames[Natives.getLibreCountry()];

//final String libre33url="https://fsll3.freestyleserver.com/Payloads/Mobile/FSLibre3/Android/Config/FSLibre3_Android_3.3_DE_config_production.json";
   String urlstring;
   if(libre3) {
      urlstring=libre3getconfigURL();
      if(urlstring==null) {
         return false;
         }
      }
   else
      urlstring=libre210url;

   try {
      URL url = new URL(urlstring);
      if(url==null)  {
         return false;
         }
      HttpURLConnection urlConnection = (HttpURLConnection) url.openConnection();
      urlConnection.setRequestMethod("GET");

      final int code=urlConnection.getResponseCode();
      if(code==HTTP_OK) {
         JSONObject object =  readJSONObject(urlConnection) ;
         final String baseurl=object.getString( "newYuUrl");
         setlibrebaseurl(libre3,baseurl);
         final var jobj = object.opt("newYuApiKey");

         if(jobj!=null)  {
            String value=jobj instanceof String?(String)jobj: String.valueOf(jobj);
            setnewYuApiKey(libre3,value);
         }
         return postgetauth(libre3);
         }
      else {
         return libreFailure("libreconfig: urlConnection.getResponseCode()="+code,!retryableResponseCode(code));
         }

      }
   catch(Throwable th) {
      return libreFailure("libreconfig:\n"+stackline(th),th);
      }
   }

private static void resendDateDialog(MainActivity context,View parent) {
   EnableControls(parent,false);
   final var sendfrom=getlabel(context,context.getString(R.string.sendfrom));
   var lasttime=System.currentTimeMillis()-89*24*60*60*1000L;
   long[] newtime={lasttime};
   final var helpbutton=getbutton(context,R.string.helpname);
   helpbutton.setOnClickListener(v-> help.help(R.string.changestart,context));
   final   var datebutton=getbutton(context, DateFormat.getDateInstance(DateFormat.DEFAULT).format(lasttime));
   var cal = Calendar.getInstance();
   var cancel=getbutton(context,R.string.cancel);
   var ok=getbutton(context, R.string.save);
   datebutton.setOnClickListener(
                v -> { 
         context.getnumberview().getdateviewal(context,newtime[0], (year,month,day)-> {
           cal.set(Calendar.YEAR,year);
           cal.set(Calendar.MONTH,month);
           cal.set(Calendar.DAY_OF_MONTH,day);
           long newmsec= cal.getTimeInMillis();
           newtime[0]=newmsec;
         datebutton.setText(DateFormat.getDateInstance(DateFormat.DEFAULT).format(newmsec));
         });

      });   
   cal.setTimeInMillis(newtime[0]);
   int[] hour={cal.get(Calendar.HOUR_OF_DAY)};
   int[]  min={cal.get(Calendar.MINUTE)};
   var timebutton=getbutton(context,  String.format(Locale.US,"%02d:%02d",hour[0],min[0] ));
   var layout=new Layout(context,(x,w,h)->{
   /*
         var width=GlucoseCurve.getwidth();
         x.setX((width-w)/2);
         x.setY(MainActivity.systembarTop);
         */
         return new int[] {w,h};
           },new View[]{helpbutton,sendfrom},new View[]{datebutton,timebutton},new View[]{ok,cancel});
   timebutton.setOnClickListener(v-> {
     layout.setVisibility(INVISIBLE);
     context.getnumberview().gettimepicker(context,hour[0], min[0], (h,m) -> {
            hour[0]=h;
            min[0]=m;
            cal.set(Calendar.HOUR_OF_DAY,h);
            cal.set(Calendar.MINUTE,m);
                  newtime[0]= cal.getTimeInMillis();
            timebutton.setText(String.format(Locale.US,"%02d:%02d",h,m));
            },()-> layout.setVisibility(View.VISIBLE));});
   layout.setBackgroundColor(Applic.backgroundcolor);

   var density= tk.glucodata.GlucoseCurve.metrics.density;
   int pad=(int)(10.0*density);
   layout.setPadding(pad,pad,pad,(int)(density*14.0));
   Runnable closeall= () -> { 
      removeContentView(layout);
      EnableControls(parent,true);
      {if(doLog) {Log.i(LOG_ID,"resendDateDialog back");};};
      };
   context.setonback(closeall);
   ok.setOnClickListener(v -> {
      context.poponback();
      askclearlibreview(context,newtime[0],closeall);
      });
   cancel.setOnClickListener(v -> context.doonback());
    var  params =    
            new FrameLayout.LayoutParams(
                    WRAP_CONTENT,
                    WRAP_CONTENT,
                    Gravity.CENTER_HORIZONTAL);
    params.topMargin=MainActivity.systembarTop;
   context.addMyContentView(layout, params);
   }

private static   void askclearlibreview(MainActivity context,long fromtime,Runnable r) {
        AlertDialog.Builder builder = new AlertDialog.Builder(context);
        var dialog=builder.setTitle(R.string.resendquestion).
    setMessage(R.string.resendmessage).
           setPositiveButton(R.string.ok, new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int id) {
               {if(doLog) {Log.i(LOG_ID,"askclearlibreview Click");};};
               Natives.clearlibreFromMSec(fromtime);
               r.run();
               }
                }) .setNegativeButton(R.string.cancel, new DialogInterface.OnClickListener() {
            public void onClick(DialogInterface dialog, int id) {
         context.setonback(r);
            }
        }).create();
   dialog.setCanceledOnTouchOutside(false);
   dialog.show();
   }

private static void      confirmGetAccountID(MainActivity context) {
        AlertDialog.Builder builder = new AlertDialog.Builder(context);
       var dialog=builder.setTitle(R.string.getaccountidquestion).
    setMessage(R.string.getaccountidmessage).
           setPositiveButton(R.string.ok, new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int id) {
         Natives.setlibreAccountIDnumber(-1L);
         Natives.askServerforAccountID();
                    }
                }) .setNegativeButton(R.string.cancel, new DialogInterface.OnClickListener() {
            public void onClick(DialogInterface dialog, int id) {
            }
        }).create();
   dialog.setCanceledOnTouchOutside(false);
   dialog.show();
   }



private static void getAccountid(MainActivity context,    Predicate<Boolean> getgegs,View settingsview,CheckDirectionBox sendto,boolean[] donothing) {
   var setmanually=Natives.manualLibreAccountIDnumber()!=-1L;
   var manual=getcheckbox(context,R.string.manual, setmanually);;
   var writedown=getlabel(context,R.string.writedown);
   writedown.setPadding((int)(tk.glucodata.GlucoseCurve.metrics.density*2),0,0,0);
   long accountidnum=Natives.getlibreAccountIDnumber();
   var editid = new EditText(context);
   editid.setText(accountidnum+"");
   editid.setImeOptions(tk.glucodata.settings.Settings.editoptions);
   editid.setInputType(InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
        editid.setMinEms(5);
   var fromlibreview=getbutton(context,R.string.fromlibreview);
   var save=getbutton(context,R.string.save);
   var close=getbutton(context,R.string.closename);

   var help=getbutton(context,R.string.helpname);

   help.setOnClickListener(v-> help(R.string.getaccountidhelp,context));
   Consumer<Boolean> domanual= isChecked -> {
      if(!isChecked) {
         fromlibreview.setVisibility(VISIBLE);
         writedown.setVisibility(GONE);
         editid.setVisibility(INVISIBLE);
         save.setVisibility(INVISIBLE);

      }
      else {
         writedown.setVisibility(VISIBLE);
         editid.setVisibility(VISIBLE);
         fromlibreview.setVisibility(GONE);
         save.setVisibility(VISIBLE);
      }
   };
   domanual.accept(setmanually);
   manual.setOnCheckedChangeListener(
         (buttonView,  isChecked) ->
            domanual.accept(isChecked)


   );
  manual.setPadding(0,0,(int)(tk.glucodata.GlucoseCurve.metrics.density*10),0);
  final Layout layout=new Layout(context, (lay, w, h) -> {
      return new int[] {w,h};}, new View[]{manual,editid,help},new View[]{writedown,fromlibreview,close,save});

      layout.setBackgroundResource(R.drawable.dialogbackground);
      int pad= (int)tk.glucodata.GlucoseCurve.metrics.density*7;
    layout.setPadding(pad,pad,pad,pad);
    var  params =    new FrameLayout.LayoutParams( WRAP_CONTENT, WRAP_CONTENT, Gravity.CENTER_HORIZONTAL);
    params.topMargin= MainActivity.systembarTop;

    context.addMyContentView(layout, params);
   Runnable closerun=()-> {
      layout.setVisibility(GONE);
      removeContentView(layout);
      config(context,  settingsview,sendto, donothing);
      };
   save.setOnClickListener(v->  {
      if(manual.isChecked()) {
         String idstr = editid.getText().toString();
         try {
            if (idstr.length() > 0) {
               long id = Long.parseLong(idstr);
               Natives.setlibreAccountIDnumber(id);

               Applic.argToaster(context, context.getString(R.string.saved)+ " "+ id, Toast.LENGTH_SHORT);
            } else {

               Applic.argToaster(context, context.getString(R.string.noaccountidspecified), Toast.LENGTH_SHORT);
               return;
            }
         } catch (Throwable th) {
            Applic.argToaster(context, context.getString(R.string.wrongformat) + idstr, Toast.LENGTH_SHORT);
            Log.stack(LOG_ID, "parse account id", th);
            return;
         }
      }
      else {
         Natives.setlibreAccountIDnumber(-1L);
         }

      context.doonback();
      });
   
   fromlibreview.setOnClickListener(v->   {
      if(!getgegs.test(true))
            return;

      confirmGetAccountID(context) ;
      }
      );

   context.setonback(closerun);
   close.setOnClickListener(v->  {
         context.doonback();
         });
   }
//      Natives.askServerforAccountID();

static boolean configured() {
   final String email=getlibreemail();
   final String pass=getlibrepass();
   return email!=null&&email.length()>=3&&pass!=null&&pass.length()>=3;
   }
/* A pause remembers when it started: a skip covers the time from there, or
   from an earlier value not sent yet, up to resuming. */
private static final String pauseprefs="libreviewpause",pausedat="pausedAt";
static void setpaused(Context context,boolean paused) {
   final var edit=context.getSharedPreferences(pauseprefs,Context.MODE_PRIVATE).edit();
   if(paused)
      edit.putLong(pausedat,System.currentTimeMillis()/1000L);
   else
      edit.remove(pausedat);
   edit.apply();
   }
private static long pausedsince(Context context) {
   return context.getSharedPreferences(pauseprefs,Context.MODE_PRIVATE).getLong(pausedat,0L);
   }
private static String clock(long sec) {
   final long ms=sec*1000L;
   final String time=DateFormat.getTimeInstance(DateFormat.SHORT).format(ms);
   if(android.text.format.DateUtils.isToday(ms))
      return time;
   return new java.text.SimpleDateFormat("EEE",Locale.getDefault()).format(ms)+" "+time;
   }
private static String glucose(long mgdL) {
   return Applic.unit==1?String.format(Locale.getDefault(),"%.1f",mgdL/Applic.mgdLmult):Long.toString(mgdL);
   }
private static final int maxstarts=72; //six hours of 5 minute values
/* Resuming after a pause: Juggluco keeps an upload position per sensor, so
   everything the pause held back would be sent now. Resuming always skips a
   window instead: from the pause, or an earlier value not sent yet, up to now
   or up to a chosen value not sent yet ("until"), including values the sensor
   delivers only later; with an earlier end the values after it are sent (a
   short low at night without the rest of the night). Sending everything takes
   the last "skip from" entry, not a button: one tap next to "skip" sent them
   all (01.12.2026).
   Cancel stays paused. The dialog names the value LibreView gets from now on
   (the one Juggluco shows) and warns while it is below 70. Returns null when
   there is nothing to ask. Framework AlertDialog, because the quick settings
   tile has no AppCompat theme; its theme is explicit, because on top of the
   app theme the text was white on a white dialog. */
private static final long noskip=-1L; //"skip from" entry that skips nothing
static android.app.AlertDialog backlogDialog(Context context,Runnable enable) {
   final long paused=pausedsince(context);
   final long[] pending=Natives.libreviewPending();
   if(paused==0L&&pending==null)
      return null;
   final var labels=new java.util.ArrayList<String>();
   final var starts=new java.util.ArrayList<Long>();
   if(paused!=0L) {
      labels.add(context.getString(R.string.libreviewpausestart,clock(paused)));
      starts.add(paused);
      }
   if(pending!=null) {
      for(int i=pending.length-2;i>=0&&starts.size()<maxstarts;i-=2) {
         if(paused!=0L&&pending[i]>=paused)
            continue;
         labels.add(clock(pending[i])+"  ·  "+glucose(pending[i+1]));
         starts.add(pending[i]);
         }
      if((paused==0L||pending[0]<paused)&&starts.get(starts.size()-1)!=pending[0]) { //the oldest stays selectable
         labels.add(clock(pending[0])+"  ·  "+glucose(pending[1]));
         starts.add(pending[0]);
         }
      }
   final int oldest=labels.size()-1;
   //after an accidental pause: send everything after all. Last entry, so it takes a deliberate choice
   //(a former "send" button next to "skip" was pressed by mistake)
   labels.add(context.getString(R.string.libreviewskipnothing));
   starts.add(noskip);
   final var message=new StringBuilder(paused!=0L?context.getString(R.string.libreviewpausedsince,clock(paused)):context.getString(R.string.libreviewpausedunknown));
   message.append("\n\n").append(context.getString(R.string.libreviewskipexplain));
   final long[] now=Natives.libreviewShownNow();
   if(now!=null&&now.length==3&&System.currentTimeMillis()/1000L-now[0]<15L*60L) {
      final boolean calibrated=now[2]=='c'||now[2]=='k';
      message.append("\n\n").append(context.getString(R.string.libreviewnowvalue,glucose(now[1]),context.getString(calibrated?R.string.libreviewkindcalibrated:R.string.libreviewkindraw)));
      if(now[1]<70L)
         message.append("\n").append(context.getString(R.string.libreviewstilllow));
      }
   final var builder=new android.app.AlertDialog.Builder(context,android.R.style.Theme_DeviceDefault_Dialog_Alert);
   final Context themed=builder.getContext();
   final var spinner=new android.widget.Spinner(themed);
   final var adapter=new android.widget.ArrayAdapter<String>(themed,android.R.layout.simple_spinner_item,labels);
   adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
   spinner.setAdapter(adapter);
   spinner.setSelection(paused!=0L?0:oldest); //unknown start: everything held back
   //"until": now, or a value not sent yet from the chosen start on, oldest first,
   //so an end shortly after the start is near the top
   final var endlabels=new java.util.ArrayList<String>();
   final var ends=new java.util.ArrayList<Long>();
   final var endspinner=new android.widget.Spinner(themed);
   final var endadapter=new android.widget.ArrayAdapter<String>(themed,android.R.layout.simple_spinner_item,endlabels);
   endadapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
   endspinner.setAdapter(endadapter);
   final Runnable fillends=()-> {
      final int chosen=spinner.getSelectedItemPosition();
      final long from=starts.get(chosen>=0?chosen:0);
      endlabels.clear();
      ends.clear();
      endlabels.add(context.getString(R.string.libreviewskipnow));
      ends.add(untilnow);
      if(from!=noskip&&pending!=null) {
         for(int i=0;i<pending.length&&ends.size()<=maxstarts;i+=2) {
            if(pending[i]<from)
               continue;
            endlabels.add(clock(pending[i])+"  ·  "+glucose(pending[i+1]));
            ends.add(pending[i]);
            }
         }
      endadapter.notifyDataSetChanged();
      endspinner.setSelection(0);
      endspinner.setEnabled(from!=noskip);
      };
   fillends.run();
   spinner.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
      @Override public void onItemSelected(android.widget.AdapterView<?> parent,View view,int position,long id) {
         fillends.run();
         }
      @Override public void onNothingSelected(android.widget.AdapterView<?> parent) {
         }
      });
   final int pad=(int)(20*themed.getResources().getDisplayMetrics().density);
   final var table=new android.widget.TableLayout(themed);
   table.setPadding(pad,pad/2,pad,0);
   table.addView(choicerow(themed,R.string.libreviewskipfrom,spinner,pad/2));
   table.addView(choicerow(themed,R.string.libreviewskipuntil,endspinner,pad/2));
   return builder.setTitle(R.string.libreviewbacklogtitle).setMessage(message).setView(table).
      setPositiveButton(R.string.libreviewresume,(dialog,id)-> {
         final int chosen=spinner.getSelectedItemPosition();
         final long from=starts.get(chosen>=0?chosen:0);
         if(from!=noskip) {
            final int endpos=endspinner.getSelectedItemPosition();
            Natives.libreviewSkipWindow(from,endpos>0&&endpos<ends.size()?ends.get(endpos):untilnow);
            }
         enable.run();
         }).
      setNegativeButton(R.string.cancel,null).create();
   }
private static final long untilnow=0L; //"until" entry: the window ends when resuming
private static android.widget.TableRow choicerow(Context themed,int text,View choice,int gap) {
   final var label=new android.widget.TextView(themed);
   label.setText(text);
   label.setTextSize(android.util.TypedValue.COMPLEX_UNIT_SP,16);
   label.setPadding(0,0,gap,0);
   final var row=new android.widget.TableRow(themed);
   row.setGravity(Gravity.CENTER_VERTICAL);
   row.addView(label);
   row.addView(choice);
   return row;
   }
public static void  config(MainActivity act, View settingsview,CheckDirectionBox sendto,boolean[] donothing) {
   EnableControls(settingsview,false);
   var emaillabel=getlabel(act,R.string.email);
   final var wasemail=getlibreemail();
   var email=getedit(act, wasemail);
        email.setMinEms(16);

   var passlabel=getlabel(act,act.getString(R.string.password)+":");
   var      editpass= new EditText(act);
        editpass.setImeOptions(editoptions);
        editpass.setInputType(InputType.TYPE_TEXT_VARIATION_PASSWORD);
        editpass.setTransformationMethod(new PasswordTransformationMethod());
        editpass.setMinEms(12);
   String passwas=getlibrepass();
   if(passwas!=null) {
      editpass.setText(passwas);
      }
   var send=getbutton(act,act.getString(R.string.sendnow));
   var ok=getbutton(act,R.string.ok);
   var cancel=getbutton(act,R.string.cancel);
   var help=getbutton(act,R.string.helpname);
   help.setOnClickListener(v-> help(R.string.libreview,act));
   final boolean isRussia=Natives.getLibreCountry()==4;
   var russia=getcheckbox(act,"RU",isRussia);
   boolean usedlibre= getuselibreview();
   var sendtolibreview=getcheckbox(act,R.string.uselibreview,usedlibre);
   var librecurrent=getcheckbox(act,R.string.librecurrent,Natives.getLibreCurrent());
   librecurrent.setOnCheckedChangeListener( (buttonView,  isChecked) -> {
      Natives.setLibreCurrent(isChecked);
      });
   var libreisviewed=getcheckbox(act,R.string.libreisviewed,Natives.getLibreIsViewed());
   libreisviewed.setOnCheckedChangeListener( (buttonView,  isChecked) -> {
      Natives.setLibreIsViewed(isChecked);
      });

   int[] nochangeamounts={0};
   var numbers=getcheckbox(act,R.string.sendamounts,Natives.getSendNumbers());
/*   sendtolibreview.setOnCheckedChangeListener( (buttonView,  isChecked) -> {
      numbers.setVisibility(isChecked?VISIBLE:INVISIBLE);;
      }); */
   var clear=getbutton(act,act.getString(R.string.changestartbutton));

     var statusview=getlabel(act,librestatus==success?(posttime+": "+librestatus):librestatus);
     int statuspad=  (int)tk.glucodata.GlucoseCurve.metrics.density*7;
   statusview.setPadding(statuspad,statuspad,statuspad,statuspad);
   
//     clear.setPadding(0,0,0,pad*5);
   long accountidnum=Natives.getlibreAccountIDnumber();
   var accountid=getlabel(act, String.valueOf(accountidnum));
   var getaccountid=getbutton(act,R.string.getaccountid);
   final Layout layout=new Layout(act, (lay, w, h) -> {
   /*
      var height=GlucoseCurve.getheight();
      var width=GlucoseCurve.getwidth();
      if(w>=width||h>=height) {
            lay.setX(0);
            }
       else {
            lay.setX((width-w)/2); 
            };
       lay.setY(MainActivity.systembarTop);
       */
       return new int[] {w,h};}, 
                new View[]{emaillabel,email},new View[]{passlabel,editpass,russia},new View[]{clear,accountid,getaccountid},new View[]{statusview},new View[]{ librecurrent,libreisviewed}, new View[]{sendtolibreview,numbers},new View[]{send,help,cancel,ok});
    layout.portraitLayout(new View[]{emaillabel,email},new View[]{passlabel,editpass},new View[]{accountid,getaccountid},new View[]{statusview},new View[]{ librecurrent,libreisviewed}, new View[]{sendtolibreview,numbers},
new View[]{russia,clear,help},
    new View[]{send,cancel,ok});

    clear.setOnClickListener(v->  {
         resendDateDialog(act,layout);
         });
   if(usedlibre) {
      send.setOnClickListener(v-> wakelibreview(0));
      }
   else  {
//      numbers.setVisibility(INVISIBLE);;
      send.setVisibility(INVISIBLE);
      }

   numbers.setOnCheckedChangeListener( (buttonView,  isChecked) -> {
      switch(nochangeamounts[0])  {
         case 0: {
            ++nochangeamounts[0];
            numbers.setChecked(!isChecked);
            LibreNumbers.mklayout(act,0,numbers,nochangeamounts,layout);
            };break;
         case  2: Natives.setSendNumbers(isChecked);break;
         };
      });
     

   Runnable closerun=()-> {
      layout.setVisibility(GONE);
      removeContentView(layout);
      EnableControls(settingsview,true);
      sendto.setChecked(usedlibre);
      donothing[0]=false;
      };
   act.setonback(closerun);
   cancel.setOnClickListener(v->  {
         act.doonback();
         });
    Predicate<Boolean> getgegs= use -> {
         String emailstr=email.getText().toString();
         String passstr=editpass.getText().toString();
         if(use) {
            if(emailstr.length()<3) {
               Applic.argToaster(act, act.getString( R.string.emailaddresstooshort)+emailstr, Toast.LENGTH_SHORT);
               return false;
               }
            if(emailstr.length()>255) {
               Applic.argToaster(act,  act.getString( R.string.emailaddresstoolong)+emailstr, Toast.LENGTH_SHORT);
               return false;
               }
            if(passstr.length()<3) {
               Applic.argToaster(act, act.getString(R.string.password8)+passstr, Toast.LENGTH_SHORT);
               return false;
               }
            if(passstr.length()>36) {
               Applic.argToaster(act,  act.getString(R.string.password36)+passstr, Toast.LENGTH_SHORT);
               return false;
               }
            }   
         if(!wasemail.equals(emailstr))
             setlibreemail(emailstr);
         setlibrepass(passstr);
         if((emailstr.length()==0&&passstr.length()==0)) {
            Natives.clearlibreFromMSec(0L);
            }
         if(isRussia!=russia.isChecked()) {
            Natives.setLibreCountry((!isRussia)?4:(Applic.unit==1?0:1));
            }
         return true;
      };
   ok.setOnClickListener(v-> {
         boolean turnonlibre=sendtolibreview.isChecked();
         if(!getgegs.test(turnonlibre))
            return;
         Runnable apply=()-> {
            if(turnonlibre!=usedlibre)
               setpaused(act,!turnonlibre);
            setuselibreview(turnonlibre);
            act.poponback();
            layout.setVisibility(GONE);
            removeContentView(layout);
            EnableControls(settingsview,true);
            sendto.setChecked(turnonlibre);
            donothing[0]=false;
            };
         final var backlog=(turnonlibre&&!usedlibre)?backlogDialog(act,apply):null;
         if(backlog!=null)
            backlog.show(); //Cancel keeps this dialog open
         else
            apply.run();
         });
   getaccountid.setOnClickListener(v->  {
         act.poponback();
         getgegs.test(false);

         layout.setVisibility(GONE);
         removeContentView(layout);
         getAccountid(act,getgegs,  settingsview,sendto, donothing);
      });
         layout.setBackgroundResource(R.drawable.dialogbackground);
         int pad= (int)tk.glucodata.GlucoseCurve.metrics.density*7;
      layout.setPadding(pad,0,pad,pad);
    var  params =    
            new FrameLayout.LayoutParams(
                    WRAP_CONTENT,
                    WRAP_CONTENT,
                    Gravity.CENTER_HORIZONTAL);
    params.topMargin=MainActivity.systembarTop;
   act.addMyContentView(layout, params);
   
   }



}






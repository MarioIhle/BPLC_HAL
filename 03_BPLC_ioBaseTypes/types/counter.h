#ifndef counter_h
#define counter_h

#include "Arduino.h"
#include "00_ioInterface.h"


class counter: public IO_Interface
{
    public:
    //init
                        counter         (){this->ioType = IO_TYPE__DIGITAL_COUNTER; this->count = 0; this->f_countingEnabled = true;}
    //Applikation
    void                disableCounter  (){this->f_countingEnabled = false;}
    void                enableCounter   (){this->f_countingEnabled = true;}
    uint64_t 	        getCount        (){return this->count;}
    void                setCount        (uint64_t COUNT){this->count = COUNT;}
    void	            resetCount      (){this->count = 0;}
	void 	            increment       (){this->count++;}	
    void 	            decrement       ()
    {
        //count ist vorzeichenlos, daher vor dem Verringern auf 0 pruefen
        if(0 < this->count)
        {
            this->count--;
        }
        else
        {
            //Bereits 0, nicht weiter verringern
        }
    }
    //Hal handling
    bool newDataAvailable(){this->count++; return false;} //cout++ ist ein kleiner Hack um über die INT isr direkt zählen zu können 
    void setHalData(u_HAL_DATA_t* P_DATA)
    {
        if(P_DATA != nullptr)
        {
            if((P_DATA->digitalIoData.state == true) && (this->previousState == false)
            && this->f_countingEnabled)
            {
                this->count++;
            } 
            this->previousState = P_DATA->digitalIoData.state; 
        }    
    }
    u_HAL_DATA_t getHalData()
    {
        u_HAL_DATA_t DATA; 
        memset(&DATA, 0, sizeof(u_HAL_DATA_t));
        return DATA;
    }


    private:
    volatile uint64_t   count; 
    volatile bool       previousState;
    bool                f_countingEnabled;  //Zählen für das auswerten der Drehzahl kurz pausieren
};
#endif
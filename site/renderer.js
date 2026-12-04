// Create Save config
async function readConfig() {
    try {
        const content = await window.electronAPI.readFile('./config/config.json')
        const config = JSON.parse(content)

        return config
    } catch (error) {
        console.error(error)
        
        const headerTitle = document.querySelector('.conf-header-title h1')
        headerTitle.textContent = 'Error not found config'

        return {
            minValue: null,
            maxValue: null,
            toggleKey: null
        }
    }
}
async function saveConfig(config) {
    try {
        await window.electronAPI.writeFile('./config/config.json', JSON.stringify(config, null, 4))
    } catch (error) {
        console.error(error)
    }
}

function initializationValues() {
    const minValue = document.querySelector('#minValue')
    const maxValue = document.querySelector('#maxValue')
    const toggleKey = document.querySelector('#toggleKey')

    minValue.value = config.minValue
    maxValue.value = config.maxValue
    toggleKey.value = config.toggleKey

    toggleKey.addEventListener('keydown', e => {
        e.preventDefault()
        toggleKey.value = e.code
        config.toggleKey = e.code
    })
}




// Initialization
let config

async function init() {
    config = await readConfig()

    initializationValues()
}

init()


// Save config and launch program
const from = document.querySelector('#from')
const minValue = document.querySelector('#minValue')
const maxValue = document.querySelector('#maxValue')
from.addEventListener('submit', async (e) => {
    e.preventDefault()

    if (typeof Number(minValue.value) !== 'number' || typeof Number(maxValue.value) !== 'number') return
    if (Number(minValue.value) > Number(maxValue.value) || Number(maxValue.value) < Number(minValue.value)) return
    if (Number(minValue.value) < 0.50 || Number(minValue.value) > 1) return
    if (Number(maxValue.value) < 1.00 || Number(maxValue.value) > 2) return
    if (Number(minValue.value) === Number(maxValue.value)) return

    config.minValue = Number(minValue.value)
    config.maxValue = Number(maxValue.value)

    try {
        await saveConfig(config)
        await window.electronAPI.launchExe()
    } catch (error) {
        console.error(error)
    }
})
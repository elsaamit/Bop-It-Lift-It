<template>
    <main class="game-page">
      <header class="game-header"> 
        <h1>LIFT IT! </h1>
        <p class="connection">{{ connectionStatus === 'connected' ? 'Connected' : 'Connecting...' }}</p>
          </header>

        <section v-if="gameState === 'idle'" class="game-content">
          <button @click="startGame" class="play-button"> START </button>
        </section>
           
        
        <section v-else-if="gameState === 'ST_PLAYING'" class="game-content">
          <div class="score-content">
            <span class="score-label">SCORE</span>
            <span class="score-number">{{ score }}</span>
          </div>

          <div class="exercise-content">
            <template v-if="exercise">
              <h2> {{ exercise.text }}</h2>
              <img v-if="exercise.image" :src="exercise.image" class="exercise-image"/>
            </template>

            <p v-else>Waiting for next exercise</p>

          <div v-if="lastUserResult" class="result-message">
            <p v-if="lastUserResult.success" class="success">NICE!</p>
            <p v-else class="fail">{{ failText }}</p>
          </div>
          </div>

          <!-- zeroing status: red = wrong, yellow = holding, green = zeroed -->
          <div v-if="exercise" :class="['zero-box', 'zero-${orientationState}']">
            <div class="handle-guide">
              <div :class="['handle-bar', requiredOrientation == 'vertical' ? 'bar-vertical' : 'bar-horizontal']"></div>
                <p v-if="repProgress && repProgress.gripOk === false" class="fail">Keep holding the grip!</p>
              </div>

              <p class="zero-title">{{ zeroMessage.title }}</p>
              <p class="zero-detail">{{ zeroMessage.detail }}</p>

              <div v-if="!zeroVerified" class="zero-progress">
                <div class="zero-progress-fill" :style="{ width: holdPercent + '%' }"></div>
                </div>
              </div>

            <button @click="stopGame" class="stop-button">STOP</button>
          </section>

      <!-- section v-else-if="gameState === 'game_over'" class="game-content"-->
      <section v-else-if="gameState === 'ST_GAME_OVER'">
        <div class="game-over-content">
          <h2>GAME OVER</h2>
          <div class="final-score"> {{ finalScore }}</div>
          <span class="score-label">FINAL SCORE</span>
          <button @click="startGame" class="play-button">PLAY AGAIN</button>
        </div>
      </section>

    </main>
</template>

<script setup>

  import {
    gameState,
    score,
    exercise,
    finalScore,
    lastUserResult,
    zeroStatus,
    zeroVerified,
    repProgress
  } from '@/services/control'

  import {
    connect,
    disconnect,
    connectionStatus,
    startGame,
    stopGame,
  } from '@/services/websocket'

  import {onMounted, onUnmounted} from 'vue'
  import { computed } from 'vue'

  onMounted(() => {
    connect()
  })

  onUnmounted(()=> {
    disconnect()
  })

  // 'waiting' | 'wrong' | 'holding' | 'ok'
  const orientationState = computed(() => {
    if (zeroVerified.value) return 'ok'
    if (!zeroStatus.value) return 'waiting'
    const s = zeroStatus.value.status
    return (s === 'wrong_grip' || s === 'wrong_orientation') ? 'wrong' : 'holding'
  })

  // which way the handle should point for this exercise
  const requiredOrientation = computed(() =>
    zeroStatus.value?.requiredOrientation ||
    (exercise.value?.curlType === 'hammer' ? 'vertical' : 'horizontal')
  )

  const holdPercent = computed(() => Math.round((zeroStatus.value?.progress || 0) * 100))

  const failText = computed(() => {
    switch (lastUserResult.value?.reason) {
      case 'grip_released': return 'KEEP HOLDING THE GRIP!'
      case 'timeout':       return 'TOO SLOW!'
      case 'wrong_curl':    return `WRONG CURL (${lastUserResult.value.detected})`
      default:              return 'TRY AGAIN!'
    }
  })

  const zeroMessage = computed(() => {
    const dir = requiredOrientation.value
    switch (orientationState.value) {
      // case 'wrong':
        // return { title: 'Wrong position', detail: `Turn the handle ${dir}` }
      case 'wrong':
        if (zeroStatus.value?.status === 'wrong_grip') {
          return zeroStatus.value.requiredGrip === 'both'
            ? { title: 'Grip both sensors', detail: 'Hold BOTH sensors' }
            : { title: 'Hold a strong grip', detail: 'Hold sensor 1' }
        }
        return { title: 'Wrong position', detail: `Turn the handle ${dir}` }
      case 'holding':
        return holdPercent.value > 0
          ? { title: 'Hold still...', detail: `Keep the handle ${dir} (${holdPercent.value}%)` }
          : { title: 'Good position', detail: 'Now hold still' }
      case 'ok':
        return { title: 'Zeroed!', detail: 'Start your curl!' }
      default:
        return { title: 'Get ready', detail: `Hold the dumbbell with the handle ${dir}` }
  }
})
</script>
<script>

export default {
  name: 'PlayView'
}
</script>

<style>
.game-page {
  min-height: 0;
  flex: 1;
  display: flex;
  flex-direction: column;
  align-items: center;
  padding: 20px 24px 30px;
  text-align: center;
  color: #f7f7f2;
}

.game-header h1 {
  font-size: 48px;
  margin: 0 0 20px;
  color: #c6ff4d;
  letter-spacing: 3px;
}

.game-content {
  width: 100%;
  max-width: 650px;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 20px;
}

.game-content h2 {
  color: #f7f7f2;
  font-size: 30px;
  margin: 0;
}

.score-content {
  display: flex;
  flex-direction: column;
  align-items: center;
  background: #202b38;
  border: 1px solid #354354;
  border-radius: 16px;
  padding: 12px 45px;
}

.score-label {
  color: #aab6c5;
  font-size: 13px;
  font-weight: 700;
  letter-spacing: 2px;
}

.score-number {
  color: #c6ff4d;
  font-size: 48px;
  font-weight: 900;
}

.exercise-content {
  width: 100%;
  background: #202b38;
  border: 1px solid #354354;
  border-radius: 20px;
  padding: 24px;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 15px;
}

.exercise-content h2 {
  color: #c6ff4d;
  font-size: 32px;
  letter-spacing: 1px;
}

.exercise-image {
  width: 100%;
  max-width: 300px;
  max-height: 300px;
  object-fit: contain;
  border-radius: 12px;
  background: white;
}

.result-message p {
  font-size: 20px;
  font-weight: 800;
  margin: 5px 0;
}

.success {
  color: #c6ff4d;
}

.fail {
  color: #ff7138;
}

.play-button {
  background: #c6ff4d;
  color: #111820;
  border: none;
  border-radius: 12px;
  padding: 15px 45px;
  font-size: 18px;
  font-weight: 900;
  letter-spacing: 1px;
  cursor: pointer;
  transition: transform 0.2s, background 0.2s;
  margin: 0px;
}

.play-button:hover {
  background: #d8ff80;
  transform: translateY(-3px);
}

.stop-button {
  background: #ff7138;
  color: white;
}

.stop-button:hover {
  background: #ff895c;
}

.game-over-content {
  background: #202b38;
  border: 1px solid #354354;
  border-radius: 20px;
  padding: 40px;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 15px;
  width: 100%;
}

.game-over-content p {
  color: #aab6c5;
}

.final-score {
  color: #c6ff4d;
  font-size: 72px;
  font-weight: 900;
}

@media (max-width: 600px) {
  .game-header h1 {
    font-size: 36px;
  }

  .exercise-content {
    padding: 16px;
  }

  .exercise-image {
    max-height: 230px;
  }

  .game-content h2 {
    font-size: 24px;
  }

.zero-box {
  border: 3px solid #999;
  border-radius: 12px;
  padding: 16px;
  margin: 16px auto;
  max-width: 360px;
  text-align: center;
  transition: background-color 0.2s, border-color 0.2s;
}
.zero-waiting { border-color: #999;    background: #f2f2f2; }
.zero-wrong   { border-color: #d93025; background: #fde7e6; }
.zero-holding { border-color: #f2a900; background: #fff6d9; }
.zero-ok      { border-color: #1e8e3e; background: #e6f4ea; }

.zero-title  { font-size: 1.4rem; font-weight: bold; margin: 8px 0 4px; }
.zero-detail { margin: 0 0 12px; }

/* dumbbell handle picture */
.handle-guide {
  height: 70px;
  display: flex;
  align-items: center;
  justify-content: center;
}
.handle-bar {
  background: #333;
  border-radius: 6px;
  transition: all 0.3s;
}
.bar-horizontal { width: 70px; height: 12px; }
.bar-vertical   { width: 12px; height: 70px; }

/* hold progress bar */
.zero-progress {
  height: 10px;
  background: #ddd;
  border-radius: 5px;
  overflow: hidden;
}
.zero-progress-fill {
  height: 100%;
  background: #1e8e3e;
  transition: width 0.2s;
}

}
</style>
